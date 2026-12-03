#define FUSE_USE_VERSION 31
#include "archive.hpp"
#include <cstdio>
#include <fuse3/fuse.h>
#include <iostream>
#include <map>
#include <memory>

using namespace inflate7z;
namespace {
std::unique_ptr<Archive> archive;
std::map<Size, Size> spans;
Size covered = 0, served = 0, last_report = 0;
constexpr char entry[] = "/archive.7z";
void record(Size start, Size end) {
  served += end - start;
  auto it = spans.lower_bound(start);
  if (it != spans.begin() && std::prev(it)->second >= start)
    --it;
  while (it != spans.end() && it->first <= end) {
    start = std::min(start, it->first);
    end = std::max(end, it->second);
    covered -= it->second - it->first;
    it = spans.erase(it);
  }
  spans.emplace_hint(it, start, end);
  covered += end - start;
  if (covered - last_report >= (Size(1) << 30) ||
      (covered == archive->total && covered != last_report)) {
    std::cerr << "covered=" << covered << " total=" << archive->total
              << " served=" << served << "\n";
    last_report = covered;
  }
}
int attributes(const char *path, struct stat *st, fuse_file_info *) {
  *st = {};
  st->st_uid = getuid();
  st->st_gid = getgid();
  if (!std::strcmp(path, "/")) {
    st->st_mode = S_IFDIR | 0555;
    st->st_nlink = 2;
    return 0;
  }
  if (std::strcmp(path, entry))
    return -ENOENT;
  st->st_mode = S_IFREG | 0444;
  st->st_nlink = 1;
  st->st_size = archive->total;
  return 0;
}
int list(const char *path, void *buf, fuse_fill_dir_t fill, off_t,
         fuse_file_info *, fuse_readdir_flags) {
  if (std::strcmp(path, "/"))
    return -ENOENT;
  for (auto name : {".", "..", entry + 1})
    fill(buf, name, nullptr, 0, static_cast<fuse_fill_dir_flags>(0));
  return 0;
}
int open_file(const char *path, fuse_file_info *fi) {
  if (std::strcmp(path, entry))
    return -ENOENT;
  if ((fi->flags & O_ACCMODE) != O_RDONLY)
    return -EACCES;
  fi->direct_io = 1;
  return 0;
}
int read_file(const char *path, char *buf, size_t len, off_t offset,
              fuse_file_info *) {
  if (std::strcmp(path, entry))
    return -ENOENT;
  if (offset < 0)
    return -EINVAL;
  try {
    size_t n = archive->read(offset, reinterpret_cast<Byte *>(buf), len);
    if (n)
      record(offset, offset + n);
    return static_cast<int>(n);
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return -EIO;
  }
}
} // namespace
int main(int argc, char **argv) {
  if (argc != 4) {
    std::cerr << "usage: inflate7z-mount INPUT LAYERS MOUNTPOINT\n";
    return 2;
  }
  try {
    archive = std::make_unique<Archive>(argv[1], parse_layers(argv[2]));
    if (archive->total > INT64_MAX)
      throw std::overflow_error("archive exceeds platform file size");
    fuse_operations ops{};
    ops.getattr = attributes;
    ops.readdir = list;
    ops.open = open_file;
    ops.read = read_file;
    const char *args[] = {argv[0], "-f", "-s", "-o", "ro", argv[3]};
    int rc = fuse_main(6, const_cast<char **>(args), &ops, nullptr);
    archive->verify();
    std::cerr << "final_covered=" << covered << " total=" << archive->total
              << " served=" << served << "\n";
    return rc;
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
