#pragma once
#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

namespace desk {
namespace fs = std::filesystem;
enum class Format { zip, seven, targz, reverse };
struct Entry {
  std::string name, modified, bytes;
  bool directory = false;
};
struct Tools {
  fs::path seven, encoder;
};
struct Job {
  std::atomic<bool> cancel{false};
  std::atomic<int> percent{-1};
  void check() const;
};
std::vector<Entry> list(const Tools &, const fs::path &, Job &);
void create(const Tools &, const std::vector<fs::path> &, const fs::path &,
            Format, int setting, Job &,
            const std::vector<std::string> &reverseSpec = {});
void test(const Tools &, const fs::path &, Job &);
void extract(const Tools &, const fs::path &,
             const std::vector<std::string> &selected,
             const fs::path &newFolder, Job &);
bool isTarGz(const fs::path &);
fs::path suggestedFolder(const fs::path &archive, const fs::path &parent);
} // namespace desk
