#include "bzip_stream.hpp"
#include <csignal>
#include <memory>
#include <random>
#ifdef _WIN32
#include <windows.h>

#include <shellapi.h>
#endif
#include <iostream>

using namespace inflate7z;
namespace {
volatile std::sig_atomic_t interrupted = 0;
void stop(int) { interrupted = 1; }

int close_fd(int fd) {
#ifdef _WIN32
  return _close(fd);
#else
  return ::close(fd);
#endif
}
class StagedFile {
  fs::path path;
  int fd = -1;

public:
  explicit StagedFile(const fs::path &directory) {
#ifdef _WIN32
    std::random_device rng;
    for (int attempt = 0; attempt < 100; ++attempt) {
      path = directory / (L".inflate7z-" + std::to_wstring(rng()) + L".tmp");
      if (!_wsopen_s(&fd, path.c_str(),
                     _O_BINARY | _O_CREAT | _O_EXCL | _O_WRONLY, _SH_DENYRW,
                     _S_IREAD | _S_IWRITE))
        return;
      if (errno != EEXIST)
        break;
    }
    throw std::runtime_error("cannot create output temporary file");
#else
    auto pattern = (directory / ".inflate7z-XXXXXX").string();
    fd = mkstemp(pattern.data());
    if (fd < 0)
      throw std::runtime_error("cannot create output temporary file");
    path = pattern;
#endif
  }
  ~StagedFile() {
    if (fd >= 0)
      close_fd(fd);
    std::error_code ec;
    fs::remove(path, ec);
  }
  void append(const Byte *data, size_t size) {
    while (size) {
      if (interrupted)
        throw std::runtime_error("cancelled");
#ifdef _WIN32
      auto n = _write(fd, data, static_cast<unsigned>(size));
#else
      auto n = ::write(fd, data, size);
#endif
      if (n < 0 && errno == EINTR)
        continue;
      if (n <= 0)
        throw std::runtime_error(std::strerror(errno));
      data += n;
      size -= static_cast<size_t>(n);
    }
  }
  void commit(const fs::path &target) {
    if (close_fd(fd)) {
      fd = -1;
      throw std::runtime_error("output close failed");
    }
    fd = -1;
    if (interrupted)
      throw std::runtime_error("cancelled");
#ifdef _WIN32
    if (!MoveFileW(path.c_str(), target.c_str()))
      throw std::system_error(GetLastError(), std::system_category(),
                              "publish output");
#else
    if (::link(path.c_str(), target.c_str()))
      throw std::runtime_error(std::strerror(errno));
#endif
  }
};
} // namespace
int run(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--help") {
    std::cout << "inflate7z estimate INPUT LAYERS\ninflate7z pack INPUT LAYERS "
                 "OUTPUT.7z\nInstead of LAYERS use --size 10MiB, --ratio 4000, "
                 "or --layers 2000,4000.\n";
    return 0;
  }
  bool estimate = argc >= 2 && std::string(argv[1]) == "estimate";
  bool packing = argc >= 2 && std::string(argv[1]) == "pack";
  bool custom = argc == (estimate ? 5 : 6);
  if ((!estimate && !packing) || (!custom && argc != (estimate ? 4 : 5))) {
    std::cerr
        << "usage: inflate7z estimate INPUT SPEC | pack INPUT SPEC OUTPUT.7z\n"
           "SPEC: LAYERS | --size SIZE | --ratio RATIO | --layers RATIO,...\n";
    return 2;
  }
  try {
    std::signal(SIGINT, stop);
    std::signal(SIGTERM, stop);
    const auto path = fs::u8path(argv[2]);
    std::unique_ptr<Archive> legacy;
    std::unique_ptr<Input> input;
    target::Plan plan;
    if (custom) {
      input = std::make_unique<Input>(path);
      plan = target::make(path, input->size, argv[3], argv[4]);
      if (!plan.by_layer)
        std::cout << "requested_bytes=" << plan.requested
                  << "\ndifference_bytes="
                  << (plan.total < plan.requested ? "-" : "")
                  << target::distance(plan.total, plan.requested) << '\n';
      for (size_t i = 1; i < plan.sizes.size(); ++i)
        std::cout << "layer_" << i << "_bytes=" << plan.sizes[i] << '\n';
    } else {
      legacy = std::make_unique<Archive>(path, parse_layers(argv[3]), estimate);
      plan.sizes = legacy->sizes;
      plan.total = legacy->total;
    }
    std::cout << "input_bytes=" << plan.sizes.front()
              << "\npayload_bytes=" << plan.sizes.back()
              << "\narchive_bytes=" << plan.total << std::endl;
    if (estimate)
      return 0;
    fs::path target = fs::absolute(fs::u8path(argv[argc - 1])),
             dir = target.parent_path();
    if (fs::exists(target))
      throw std::runtime_error("output already exists");
    if (plan.total > INT64_MAX || fs::space(dir).available < plan.total)
      throw std::runtime_error(
          "output exceeds available disk space or platform file size");
    StagedFile out(dir);
    Bytes buf(1 << 20);
    if (custom) {
      size_t used = 0;
      Size written = 0;
      bz::write(*input, path, plan, [&](const Byte *data, size_t n) {
        written = checked_add(written, n);
        while (n) {
          size_t take = std::min(n, buf.size() - used);
          std::memcpy(buf.data() + used, data, take);
          used += take;
          data += take;
          n -= take;
          if (used == buf.size()) {
            out.append(buf.data(), used);
            used = 0;
          }
        }
      });
      if (written != plan.total)
        throw std::logic_error("archive size mismatch");
      if (used)
        out.append(buf.data(), used);
    } else {
      for (Size pos = 0; pos < plan.total;) {
        size_t n = legacy->read(pos, buf.data(), buf.size());
        out.append(buf.data(), n);
        pos += n;
      }
      legacy->verify();
    }
    out.commit(target);
    return 0;
  } catch (const std::exception &e) {
    std::cerr << "inflate7z: " << e.what() << '\n';
    return 1;
  }
}

int main(int argc, char **argv) {
#ifdef _WIN32
  LPWSTR *args = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (!args)
    return 2;
  std::vector<std::string> utf8;
  for (int i = 0; i < argc; ++i)
    utf8.push_back(fs::path(args[i]).u8string());
  LocalFree(args);
  std::vector<char *> ptrs;
  for (auto &s : utf8)
    ptrs.push_back(s.data());
  return run(argc, ptrs.data());
#else
  return run(argc, argv);
#endif
}
