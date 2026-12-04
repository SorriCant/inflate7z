#include "jobs.hpp"
#include "../target.hpp"
#include <chrono>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <thread>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#ifdef __APPLE__
#include <crt_externs.h>
#else
#include <linux/fs.h>
#include <sys/syscall.h>
extern char **environ;
#endif
#endif

namespace desk {
using Args = std::vector<std::string>;
void Job::check() const {
  if (cancel)
    throw std::runtime_error("操作已取消");
}

class Temp {
public:
  fs::path path;
  explicit Temp(const fs::path &parent) {
    std::random_device random;
    for (int i = 0; i < 64; ++i) {
      path = parent / fs::u8path(".inflate7z-job-" + std::to_string(random()) +
                                 "-" + std::to_string(random()));
#ifdef _WIN32
      if (fs::create_directory(path))
        return;
#else
      if (::mkdir(path.c_str(), 0700) == 0)
        return;
      if (errno != EEXIST)
        throw std::system_error(errno, std::generic_category(),
                                "create temporary directory");
#endif
    }
    throw std::runtime_error("无法创建临时目录");
  }
  ~Temp() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
  Temp(const Temp &) = delete;
};
static void publish(const fs::path &from, const fs::path &to) {
#ifdef _WIN32
  if (!MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH))
    throw std::system_error(GetLastError(), std::system_category(), "publish");
#elif defined(__APPLE__)
  if (renamex_np(from.c_str(), to.c_str(), RENAME_EXCL))
    throw std::system_error(errno, std::generic_category(), "publish");
#else
  if (syscall(SYS_renameat2, AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(),
              RENAME_NOREPLACE))
    throw std::system_error(errno, std::generic_category(), "publish");
#endif
}
static std::string lower(std::string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z')
      c = static_cast<char>(c + 32);
  return s;
}
bool isTarGz(const fs::path &p) {
  auto name = lower(p.filename().u8string());
  auto ends = [&](const std::string &suffix) {
    return name.size() >= suffix.size() &&
           name.compare(name.size() - suffix.size(), suffix.size(), suffix) ==
               0;
  };
  return ends(".tar.gz") || ends(".tgz");
}
fs::path suggestedFolder(const fs::path &p, const fs::path &parent) {
  auto base = p.stem();
  if (lower(base.extension().u8string()) == ".tar" && isTarGz(p))
    base = base.stem();
  if (base.empty() || base == "." || base == "..")
    base = "extracted";
  fs::path dest = parent / base;
  for (unsigned i = 2; fs::exists(dest); ++i)
    dest =
        parent / fs::u8path(base.u8string() + " (" + std::to_string(i) + ")");
  return dest;
}
#ifdef _WIN32
static std::wstring quote(const std::wstring &s) {
  std::wstring result = L"\"";
  size_t slashes = 0;
  for (auto c : s) {
    if (c == L'\\') {
      ++slashes;
      continue;
    }
    result.append(c == L'"' ? 2 * slashes + 1 : slashes, L'\\');
    result += c;
    slashes = 0;
  }
  result.append(2 * slashes, L'\\');
  return result + L"\"";
}
struct Handle {
  HANDLE value = INVALID_HANDLE_VALUE;
  ~Handle() {
    if (value && value != INVALID_HANDLE_VALUE)
      CloseHandle(value);
  }
};
#endif
static int launch(const fs::path &exe, const Args &args, const fs::path &cwd,
                  const fs::path &out, const fs::path &err, Job &job,
                  const fs::path &observed = {}, uint64_t total = 0) {
  job.check();
  auto progress = [&] {
    if (total && !observed.empty()) {
      std::error_code ec;
      auto size = fs::file_size(observed, ec);
      if (ec) {
        // The CLI writes beside the output and publishes atomically on success.
        for (const auto &file :
             fs::directory_iterator(observed.parent_path(), ec)) {
          if (file.path().filename().u8string().rfind(".inflate7z-", 0) == 0) {
            size = file.file_size(ec);
            break;
          }
        }
      }
      if (!ec && size != uintmax_t(-1))
        job.percent = std::min(99, static_cast<int>(100.0 * size / total));
    }
  };
#ifdef _WIN32
  SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
  Handle stdoutFile{CreateFileW(out.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                                nullptr)};
  Handle stderrFile{CreateFileW(err.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                                nullptr)};
  Handle nullIn{CreateFileW(L"NUL", GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                            OPEN_EXISTING, 0, nullptr)};
  if (stdoutFile.value == INVALID_HANDLE_VALUE ||
      stderrFile.value == INVALID_HANDLE_VALUE ||
      nullIn.value == INVALID_HANDLE_VALUE)
    throw std::runtime_error("无法创建后台任务输出");
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdInput = nullIn.value;
  si.hStdOutput = stdoutFile.value;
  si.hStdError = stderrFile.value;
  PROCESS_INFORMATION pi{};
  std::wstring command = quote(exe.wstring());
  for (const auto &arg : args)
    command += L" " + quote(fs::u8path(arg).wstring());
  if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE,
                      CREATE_NO_WINDOW, nullptr, cwd.c_str(), &si, &pi))
    throw std::system_error(GetLastError(), std::system_category(),
                            "start archive engine");
  Handle process{pi.hProcess}, thread{pi.hThread};
  while (WaitForSingleObject(process.value, 50) == WAIT_TIMEOUT) {
    if (job.cancel)
      TerminateProcess(process.value, 1);
    progress();
  }
  DWORD status = 1;
  GetExitCodeProcess(process.value, &status);
  job.check();
  return static_cast<int>(status);
#else
  posix_spawn_file_actions_t actions;
  int e = posix_spawn_file_actions_init(&actions);
  if (e)
    throw std::system_error(e, std::generic_category());
  struct Guard {
    posix_spawn_file_actions_t *a;
    ~Guard() { posix_spawn_file_actions_destroy(a); }
  } guard{&actions};
  auto ok = [](int r) {
    if (r)
      throw std::system_error(r, std::generic_category(),
                              "start archive engine");
  };
  ok(posix_spawn_file_actions_addchdir_np(&actions, cwd.c_str()));
  ok(posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0));
  ok(posix_spawn_file_actions_addopen(&actions, 1, out.c_str(),
                                      O_WRONLY | O_CREAT | O_TRUNC, 0600));
  ok(posix_spawn_file_actions_addopen(&actions, 2, err.c_str(),
                                      O_WRONLY | O_CREAT | O_TRUNC, 0600));
  std::vector<std::string> storage{exe.string()};
  storage.insert(storage.end(), args.begin(), args.end());
  std::vector<char *> av;
  for (auto &s : storage)
    av.push_back(s.data());
  av.push_back(nullptr);
  pid_t child;
#ifdef __APPLE__
  auto env = *_NSGetEnviron();
#else
  auto env = environ;
#endif
  ok(posix_spawn(&child, exe.c_str(), &actions, nullptr, av.data(), env));
  int status;
  for (;;) {
    auto waited = waitpid(child, &status, WNOHANG);
    if (waited == child)
      break;
    if (waited < 0 && errno != EINTR)
      throw std::system_error(errno, std::generic_category(), "waitpid");
    if (job.cancel)
      kill(child, SIGKILL);
    progress();
    std::this_thread::sleep_for(std::chrono::milliseconds(45));
  }
  job.check();
  return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
#endif
}
static std::string detail(const fs::path &path) {
  std::ifstream f(path, std::ios::binary);
  std::string s(2048, '\0');
  f.read(s.data(), s.size());
  s.resize(f.gcount());
  return s;
}
static void seven(const Tools &t, Args args, Temp &tmp, Job &job,
                  fs::path cwd = {}, fs::path output = {}) {
  args.insert(args.begin() + 1,
              {"-sccUTF-8", "-scsUTF-8", "-bd", "-bb0", "-bsp0"});
  if (output.empty())
    output = tmp.path / "stdout";
  auto errors = tmp.path / "stderr";
  int rc =
      launch(t.seven, args, cwd.empty() ? tmp.path : cwd, output, errors, job);
  if (rc) {
    auto msg = detail(errors);
    if (msg.empty() && output == tmp.path / "stdout")
      msg = detail(output);
    throw std::runtime_error("7-Zip (" + std::to_string(rc) + ")\n" + msg);
  }
}
static fs::path payload(const Tools &tools, const fs::path &archive, Temp &tmp,
                        Job &job) {
  if (!isTarGz(archive))
    return archive;
  auto tar = tmp.path / "contents.tar";
  seven(tools, {"x", "-tgzip", "-so", "--", archive.u8string()}, tmp, job, {},
        tar);
  return tar;
}
static void checkEntry(const Entry &entry) {
  std::string name = entry.name;
  std::replace(name.begin(), name.end(), '\\', '/');
  if (name.empty() || name[0] == '/' || name.find(':') != std::string::npos ||
      name.find_first_of("\n\r") != std::string::npos)
    throw std::runtime_error("归档条目路径不受支持: " + name);
  for (const auto &part : fs::u8path(name))
    if (part == "..")
      throw std::runtime_error("归档包含父目录路径: " + name);
}
static std::vector<Entry> readList(const Tools &t, const fs::path &path,
                                   Temp &tmp, Job &job) {
  seven(t, {"l", "-slt", "-ba", "--", path.u8string()}, tmp, job);
  std::ifstream f(tmp.path / "stdout", std::ios::binary);
  std::vector<Entry> result;
  Entry entry;
  std::string line;
  auto finish = [&] {
    if (!entry.name.empty()) {
      checkEntry(entry);
      result.push_back(entry);
    }
    entry = {};
  };
  while (std::getline(f, line)) {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    auto k = line.find(" = ");
    if (line.empty()) {
      finish();
      continue;
    }
    if (k == std::string::npos)
      continue;
    auto key = line.substr(0, k), value = line.substr(k + 3);
    if (key == "Path") {
      finish();
      entry.name = value;
#ifdef _WIN32
      std::replace(entry.name.begin(), entry.name.end(), '\\', '/');
#endif
    } else if (key == "Folder")
      entry.directory = value == "+";
    else if (key == "Size")
      entry.bytes = value;
    else if (key == "Modified")
      entry.modified = value;
    else if (key == "Attributes" && !value.empty() && value[0] == 'D')
      entry.directory = true;
    else if ((key == "Symbolic Link" || key == "Hard Link") && !value.empty())
      throw std::runtime_error(
          "归档包含链接条目，当前版本支持普通文件与目录。");
  }
  finish();
  return result;
}
std::vector<Entry> list(const Tools &t, const fs::path &path, Job &job) {
  Temp tmp(fs::temp_directory_path());
  return readList(t, payload(t, path, tmp, job), tmp, job);
}
void test(const Tools &t, const fs::path &path, Job &job) {
  Temp tmp(fs::temp_directory_path());
  auto inner = payload(t, path, tmp, job);
  seven(t, {"t", "--", inner.u8string()}, tmp, job);
}
void extract(const Tools &t, const fs::path &path, const Args &selected,
             const fs::path &dest, Job &job) {
  if (fs::exists(dest))
    throw std::runtime_error("输出目录已存在");
  Temp tmp(dest.parent_path());
  auto inner = payload(t, path, tmp, job);
  readList(t, inner, tmp, job);
  auto staging = tmp.path / "files";
  fs::create_directory(staging);
  Args args = {"x", "-y", "-spd", "-o" + staging.u8string()};
  if (!selected.empty()) {
    auto includes = tmp.path / "selected.lst";
    std::ofstream stream(includes, std::ios::binary);
    for (const auto &name : selected) {
      checkEntry({name, {}, {}, false});
      stream << name << '\n';
    }
    stream.close();
    if (!stream)
      throw std::runtime_error("无法写入选取列表");
    args.push_back("-i@" + includes.u8string());
  }
  args.insert(args.end(), {"--", inner.u8string()});
  seven(t, args, tmp, job);
  job.check();
  publish(staging, dest);
}
void create(const Tools &t, const std::vector<fs::path> &inputs,
            const fs::path &dest, Format format, int setting, Job &job,
            const Args &reverseSpec) {
  if (inputs.empty() || fs::exists(dest))
    throw std::runtime_error("请选择输入文件和一个尚不存在的输出路径");
  Temp tmp(dest.parent_path());
  auto candidate = tmp.path / (format == Format::zip     ? "output.zip"
                               : format == Format::targz ? "output.gz"
                                                         : "output.7z");
  if (format == Format::reverse) {
    if (inputs.size() != 1 ||
        (reverseSpec.empty() && (setting < 1 || setting > 7)))
      throw std::runtime_error("反向压缩需要一个普通文件及有效参数");
    Args args{"pack", inputs.front().u8string()};
    uint64_t total;
    if (reverseSpec.empty()) {
      total = inflate7z::Archive(inputs.front(), setting, true).total;
      args.push_back(std::to_string(setting));
    } else {
      if (reverseSpec.size() != 2)
        throw std::invalid_argument("invalid reverse options");
      inflate7z::Input source(inputs.front());
      total = inflate7z::target::make(inputs.front(), source.size,
                                      reverseSpec[0], reverseSpec[1])
                  .total;
      args.insert(args.end(), reverseSpec.begin(), reverseSpec.end());
    }
    args.push_back(candidate.u8string());
    auto errors = tmp.path / "stderr";
    int rc = launch(t.encoder, args, tmp.path, tmp.path / "stdout", errors, job,
                    candidate, total);
    if (rc)
      throw std::runtime_error(detail(errors));
  } else {
    std::map<fs::path, Args> groups;
    std::set<std::string> roots;
    for (const auto &item : inputs) {
      if (!fs::exists(item))
        throw std::runtime_error("输入已不存在: " + item.u8string());
      if (!roots.insert(lower(item.filename().u8string())).second)
        throw std::runtime_error("归档内有同名顶层项目");
      if (fs::is_directory(item)) {
        auto rel =
            fs::weakly_canonical(dest).lexically_relative(fs::canonical(item));
        if (!rel.empty() && *rel.begin() != "..")
          throw std::runtime_error("请选择输入文件夹以外的保存位置");
      }
      groups[item.parent_path()].push_back("./" + item.filename().u8string());
    }
    const bool tar = format == Format::targz;
    auto stage = tar ? tmp.path / "contents.tar" : candidate;
    std::string type = tar ? "tar" : (format == Format::zip ? "zip" : "7z");
    for (auto &group : groups) {
      Args args = {"a", "-y", "-spd", "-t" + type};
      if (!tar)
        args.push_back("-mx=" + std::to_string(setting));
      args.insert(args.end(), {"--", stage.u8string()});
      args.insert(args.end(), group.second.begin(), group.second.end());
      seven(t, args, tmp, job, group.first);
    }
    if (tar)
      seven(t,
            {"a", "-tgzip", "-mx=" + std::to_string(setting), "--",
             candidate.u8string(), stage.filename().u8string()},
            tmp, job);
  }
  job.check();
  publish(candidate, dest);
}
} // namespace desk
