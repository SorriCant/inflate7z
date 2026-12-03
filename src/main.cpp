#include "archive.hpp"
#include <csignal>
#include <iostream>

using namespace inflate7z;
namespace {
volatile std::sig_atomic_t interrupted = 0;
void stop(int) { interrupted = 1; }

class StagedFile {
  fs::path path;
  int fd = -1;

public:
  explicit StagedFile(const fs::path &directory) {
    auto pattern = (directory / ".inflate7z-XXXXXX").string();
    fd = mkstemp(pattern.data());
    if (fd < 0)
      throw std::runtime_error("cannot create output temporary file");
    path = pattern;
  }
  ~StagedFile() {
    if (fd >= 0)
      ::close(fd);
    ::unlink(path.c_str());
  }
  void append(const Byte *data, size_t size) {
    while (size) {
      if (interrupted)
        throw std::runtime_error("cancelled");
      auto n = ::write(fd, data, size);
      if (n < 0 && errno == EINTR)
        continue;
      if (n <= 0)
        throw std::runtime_error(std::strerror(errno));
      data += n;
      size -= static_cast<size_t>(n);
    }
  }
  void commit(const fs::path &target) {
    if (::close(fd)) {
      fd = -1;
      throw std::runtime_error("output close failed");
    }
    fd = -1;
    if (interrupted)
      throw std::runtime_error("cancelled");
    if (::link(path.c_str(), target.c_str()))
      throw std::runtime_error(std::strerror(errno));
  }
};
} // namespace
int main(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--help") {
    std::cout << "inflate7z estimate INPUT LAYERS\ninflate7z pack INPUT LAYERS "
                 "OUTPUT.7z\n";
    return 0;
  }
  bool estimate = argc == 4 && std::string(argv[1]) == "estimate";
  if (!estimate && !(argc == 5 && std::string(argv[1]) == "pack")) {
    std::cerr << "usage: inflate7z estimate INPUT LAYERS | pack INPUT LAYERS "
                 "OUTPUT.7z\n";
    return 2;
  }
  try {
    std::signal(SIGINT, stop);
    std::signal(SIGTERM, stop);
    Archive archive(argv[2], parse_layers(argv[3]), estimate);
    std::cout << "input_bytes=" << archive.sizes.front()
              << "\npayload_bytes=" << archive.sizes.back()
              << "\narchive_bytes=" << archive.total << std::endl;
    if (estimate)
      return 0;
    fs::path target = fs::absolute(argv[4]), dir = target.parent_path();
    if (fs::exists(target))
      throw std::runtime_error("output already exists");
    if (archive.total > INT64_MAX || fs::space(dir).available < archive.total)
      throw std::runtime_error(
          "output exceeds available disk space or platform file size");
    StagedFile out(dir);
    Bytes buf(1 << 20);
    for (Size pos = 0; pos < archive.total;) {
      size_t n = archive.read(pos, buf.data(), buf.size());
      out.append(buf.data(), n);
      pos += n;
    }
    archive.verify();
    out.commit(target);
    return 0;
  } catch (const std::exception &e) {
    std::cerr << "inflate7z: " << e.what() << '\n';
    return 1;
  }
}
