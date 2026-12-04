// Exercises the desktop job layer against the actual installed helper binaries.
#include "../src/desktop/jobs.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace desk;
static void require(bool condition, const std::string &detail) {
  if (!condition)
    throw std::runtime_error(detail);
}
static std::string contents(const fs::path &p) {
  std::ifstream f(p, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(f), {});
}
int main(int argc, char **argv) {
  try {
    if (argc != 4)
      throw std::runtime_error(
          "desktop-check ENGINE ENCODER NEW_TEST_DIRECTORY");
    Tools tools{fs::absolute(fs::u8path(argv[1])),
                fs::absolute(fs::u8path(argv[2]))};
    Job job;
    fs::path root = fs::absolute(fs::u8path(argv[3]));
    require(fs::create_directory(root), "fresh directory required");
    auto src = root / fs::u8path("中文 & spaces");
    fs::create_directories(src / "folder");
    auto input = src / fs::u8path("例子 A.txt");
    std::ofstream(input) << "A";
    std::ofstream(src / "folder/b.txt") << "B";
    auto extra = root / "second";
    fs::create_directory(extra);
    std::ofstream(extra / "other.txt") << "C";
    for (auto format : {Format::zip, Format::seven, Format::targz}) {
      auto name =
          format == Format::zip
              ? "normal.zip"
              : (format == Format::seven ? "normal.7z" : "normal.tar.gz");
      auto out = root / name;
      create(tools, {input, src / "folder", extra / "other.txt"}, out, format,
             5, job);
      auto entries = list(tools, out, job);
      require(entries.size() >= 3, "listing lost entries");
      test(tools, out, job);
      auto all = root / (std::string("all-") + name);
      extract(tools, out, {}, all, job);
      require(contents(all / input.filename()) == "A" &&
                  contents(all / "folder/b.txt") == "B" &&
                  contents(all / "other.txt") == "C",
              "round trip failed");
      auto part = root / (std::string("selection-") + name);
      extract(tools, out, {"folder"}, part, job);
      require(contents(part / "folder/b.txt") == "B" &&
                  !fs::exists(part / input.filename()) &&
                  !fs::exists(part / "other.txt"),
              "folder selection failed");
      std::cout << name
                << " create/list/test/full and selective extraction passed\n";
    }
    for (int n = 1; n <= 3; ++n) {
      auto out = root / ("reverse-" + std::to_string(n) + ".7z");
      create(tools, {input}, out, Format::reverse, n, job);
      auto dest = root / ("restore-" + std::to_string(n));
      extract(tools, out, {}, dest, job);
      require(contents(dest / input.filename()) == "A",
              "reverse round trip failed");
      test(tools, out, job);
      std::cout << "reverse layer " << n << " passed\n";
    }
    for (auto spec :
         std::vector<std::vector<std::string>>{{"--size", "10000 B"},
                                               {"--ratio", "4000"},
                                               {"--layers", "48,32"}}) {
      auto out = root / (spec[0] + ".7z");
      create(tools, {input}, out, Format::reverse, 1, job, spec);
      if (spec[0] != "--layers")
        require(fs::file_size(out) == (spec[0] == "--size" ? 10000 : 4000),
                "missed final target");
      auto dest = root / (spec[0] + "-restored");
      extract(tools, out, {}, dest, job);
      require(contents(dest / input.filename()) == "A",
              "BZip2 target round trip failed");
    }
    for (const auto &file : {"note.tar", "note.txt.gz", "note.rar"}) {
      auto fixture = fs::absolute(fs::path("tests/desktop-fixtures") / file);
      require(!list(tools, fixture, job).empty(), "fixture listing failed");
      test(tools, fixture, job);
      auto dest = root / (std::string("read-") + file);
      extract(tools, fixture, {}, dest, job);
      require(contents(dest / "note.txt") == "archive fixture\n",
              "fixture extraction failed");
      std::cout << file << " extraction passed\n";
    }
    job.cancel = true;
    auto cancelled = root / "cancelled.zip";
    try {
      create(tools, {input}, cancelled, Format::zip, 1, job);
    } catch (const std::exception &) {
    }
    require(!fs::exists(cancelled), "cancel left a published archive");
    std::cout << "PASS\n";
    return 0;
  } catch (const std::exception &e) {
    std::cerr << e.what() << "\n";
    return 1;
  }
}
