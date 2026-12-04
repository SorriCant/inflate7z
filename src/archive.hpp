#pragma once
#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#include <share.h>
#else
#include <unistd.h>
#endif
#include <vector>

namespace inflate7z {
using Byte = uint8_t;
using Size = uint64_t;
using Bytes = std::vector<Byte>;
namespace fs = std::filesystem;

inline Size checked_add(Size a, Size b) {
  if (b > UINT64_MAX - a)
    throw std::overflow_error("size exceeds a 7z uint64 field");
  return a + b;
}
inline Size next_layer(Size n) {
  const Size pairs = n / 2;
  if (pairs > UINT64_MAX / 579)
    throw std::overflow_error("size exceeds a 7z uint64 field");
  return checked_add(pairs * 579, n % 2 ? 290 : 0);
}
inline unsigned parse_layers(const char *str) {
  unsigned n = 0;
  auto end = str + std::strlen(str);
  auto result = std::from_chars(str, end, n);
  if (result.ec != std::errc{} || result.ptr != end || n < 1 || n > 64)
    throw std::invalid_argument("layers must be an integer from 1 to 64");
  return n;
}
inline void le(Bytes &dst, Size n, unsigned count) {
  for (unsigned i = 0; i < count; ++i, n >>= 8)
    dst.push_back(static_cast<Byte>(n));
}
inline void number(Bytes &dst, Size n) {
  for (unsigned i = 0; i < 8; ++i) {
    if (n < (Size(1) << (7 * (i + 1)))) {
      dst.push_back(static_cast<Byte>((256 - (256 >> i)) | (n >> (8 * i))));
      le(dst, n, i);
      return;
    }
  }
  dst.push_back(255);
  le(dst, n, 8);
}
inline uint32_t update_crc(uint32_t previous, const Byte *data, size_t length) {
  static const auto table = [] {
    std::array<uint32_t, 256> t{};
    for (unsigned i = 0; i < t.size(); ++i) {
      uint32_t v = i;
      for (int bit = 0; bit < 8; ++bit)
        v = (v >> 1) ^ ((v & 1) ? 0xEDB88320u : 0u);
      t[i] = v;
    }
    return t;
  }();
  uint32_t v = ~previous;
  for (size_t i = 0; i < length; ++i)
    v = table[(v ^ data[i]) & 255] ^ (v >> 8);
  return ~v;
}
inline uint32_t checksum(const Bytes &data) {
  return update_crc(0, data.data(), data.size());
}

class Bits {
public:
  Bytes data;
  unsigned count = 0;
  void bit(unsigned n) {
    if (!(count % 8))
      data.push_back(0);
    data.back() |= (n & 1) << (count++ % 8);
  }
  void field(unsigned v, unsigned width) {
    for (unsigned i = 0; i < width; ++i)
      bit(v >> i);
  }
  void code(unsigned v, unsigned width) {
    while (width)
      bit(v >> --width);
  }
};
inline std::vector<unsigned> canonical(const std::vector<unsigned> &lengths) {
  std::vector<unsigned> codes(lengths.size());
  unsigned next = 0;
  for (unsigned depth = 1; depth <= 15; ++depth) {
    next <<= 1;
    for (size_t i = 0; i < lengths.size(); ++i)
      if (lengths[i] == depth)
        codes[i] = next++;
  }
  return codes;
}

// One dynamic block is 2316 bits. Two consecutive literals occupy exactly
// 579 bytes; the odd literal starts in the high nibble of byte 289.
struct Blocks {
  static constexpr size_t pair_size = 579;
  std::array<std::array<Byte, 290>, 256> aligned{}, shifted{};
  Blocks() {
    std::vector<unsigned> ll(257, 15);
    for (unsigned depth = 1; depth <= 15; ++depth)
      if ((32768 - 257) & (1 << (15 - depth)))
        ll.push_back(depth);
    ll.resize(286, 0);
    std::vector<unsigned> distances(30, 5), meta(16, 7);
    distances[0] = distances[1] = 4;
    meta.insert(meta.end(), {1, 2, 3});
    const auto lit = canonical(ll), cl = canonical(meta);
    Bits header;
    header.field(0, 1);
    header.field(2, 2); // BFINAL is patched at the end.
    header.field(29, 5);
    header.field(29, 5);
    header.field(15, 4);
    for (unsigned i :
         {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15})
      header.field(meta[i], 3);
    for (auto n : ll)
      header.code(cl[n], meta[n]);
    for (auto n : distances)
      header.code(cl[n], meta[n]);
    for (unsigned value = 0; value < 256; ++value) {
      Bits block = header;
      block.code(lit[value], 15);
      block.code(lit[256], 15);
      if (block.count != 2316)
        throw std::logic_error("incorrect block template");
      std::copy(block.data.begin(), block.data.end(), aligned[value].begin());
      for (size_t i = 0; i < 290; ++i)
        shifted[value][i] = static_cast<Byte>(
            (aligned[value][i] << 4) | (i ? aligned[value][i - 1] >> 4 : 0));
    }
  }
  void pair(Byte a, Byte b, Byte *dst) const {
    std::memcpy(dst, aligned[a].data(), 289);
    std::memcpy(dst + 289, shifted[b].data(), 290);
    dst[289] |= aligned[a][289];
  }
};
class Input {
  int fd;
#ifdef _WIN32
  struct _stat64 initial{};

public:
  Size size;
  explicit Input(const fs::path &p) : fd(-1) {
    if (_wsopen_s(&fd, p.c_str(), _O_RDONLY | _O_BINARY, _SH_DENYWR, 0) ||
        fd < 0)
      throw std::runtime_error("cannot open input");
    if (_fstat64(fd, &initial) || (initial.st_mode & _S_IFMT) != _S_IFREG) {
      _close(fd);
      throw std::runtime_error("expected a regular file");
    }
    size = static_cast<Size>(initial.st_size);
  }
  Input(const Input &) = delete;
  ~Input() { _close(fd); }
  void read(Size offset, Byte *dst, size_t len) const {
    if (_lseeki64(fd, offset, SEEK_SET) < 0)
      throw std::runtime_error("seek failed");
    while (len) {
      int n =
          _read(fd, dst, static_cast<unsigned>(std::min<size_t>(len, 1 << 20)));
      if (n <= 0)
        throw std::runtime_error("cannot read input");
      dst += n;
      len -= n;
    }
  }
  void verify() const {
    struct _stat64 now{};
    if (_fstat64(fd, &now) || now.st_size != initial.st_size ||
        now.st_mtime != initial.st_mtime)
      throw std::runtime_error("input changed during encoding");
  }
#else
  struct stat initial{};

public:
  Size size;
  explicit Input(const fs::path &p)
      : fd(::open(p.c_str(), O_RDONLY | O_NONBLOCK)) {
    if (fd < 0)
      throw std::runtime_error("cannot open input");
    if (fstat(fd, &initial) || !S_ISREG(initial.st_mode) ||
        initial.st_size < 0) {
      ::close(fd);
      throw std::runtime_error("expected a regular file");
    }
    size = static_cast<Size>(initial.st_size);
  }
  Input(const Input &) = delete;
  ~Input() { ::close(fd); }
  void read(Size offset, Byte *dst, size_t len) const {
    while (len) {
      auto got = pread(fd, dst, len, static_cast<off_t>(offset));
      if (got < 0 && errno == EINTR)
        continue;
      if (got <= 0)
        throw std::runtime_error("cannot read input or input changed");
      dst += got;
      offset += got;
      len -= static_cast<size_t>(got);
    }
  }
  void verify() const {
    struct stat s{};
    if (fstat(fd, &s))
      throw std::runtime_error("cannot stat input");
#ifdef __APPLE__
    auto a = initial.st_mtimespec, b = s.st_mtimespec;
#else
    auto a = initial.st_mtim, b = s.st_mtim;
#endif
    if (initial.st_size != s.st_size || a.tv_sec != b.tv_sec ||
        a.tv_nsec != b.tv_nsec)
      throw std::runtime_error("input changed during encoding");
  }
#endif
  uint32_t crc() const {
    Bytes buffer(262144);
    uint32_t value = 0;
    for (Size pos = 0; pos < size;) {
      size_t n = static_cast<size_t>(std::min<Size>(buffer.size(), size - pos));
      read(pos, buffer.data(), n);
      value = update_crc(value, buffer.data(), n);
      pos += n;
    }
    verify();
    return static_cast<uint32_t>(value);
  }
};
inline void framing(const fs::path &path, const std::vector<Size> &sizes,
                    Byte method, uint32_t crc, Bytes &prefix, Bytes &suffix) {
  const auto layers = sizes.size() - 1;
  Bytes &h = suffix;
  h.push_back(1); // kHeader
  if (sizes.front()) {
    h.insert(h.end(), {4, 6, 0, 1, 9});
    number(h, sizes.back()); // PackInfo
    h.insert(h.end(), {0, 7, 11, 1, 0});
    number(h, layers); // one folder
    for (unsigned i = 0; i < layers; ++i)
      h.insert(h.end(), {3, 4, method, Byte(method == 1 ? 8 : 2)});
    for (unsigned i = 1; i < layers; ++i) {
      number(h, i);
      number(h, i - 1);
    }
    h.push_back(12);
    for (unsigned i = layers; i > 0; --i)
      number(h, sizes[i - 1]);
    h.insert(h.end(), {10, 1});
    le(h, crc, 4);
    h.insert(h.end(), {0, 8, 0, 0});
  }
  h.insert(h.end(), {5, 1});
  if (!sizes.front())
    h.insert(h.end(), {14, 1, 128, 15, 1, 128}); // empty stream, regular file
  Bytes name{0};
  for (char16_t c : path.filename().u16string())
    le(name, c, 2);
  le(name, 0, 2);
  h.push_back(17);
  number(h, name.size());
  h.insert(h.end(), name.begin(), name.end());
  h.insert(h.end(), {21, 6, 1, 0});
  le(h, 0x20, 4);
  h.insert(h.end(), {0, 0});
  Bytes start;
  le(start, sizes.back(), 8);
  le(start, h.size(), 8);
  le(start, checksum(h), 4);
  prefix = {0x37, 0x7a, 0xbc, 0xaf, 0x27, 0x1c, 0, 4};
  le(prefix, checksum(start), 4);
  prefix.insert(prefix.end(), start.begin(), start.end());
}
class Archive {
  Input source;
  Blocks blocks;
  Bytes prefix, suffix;
  void read_level(unsigned level, Size pos, Byte *dst, size_t n) const {
    if (!n)
      return;
    if (level == 0) {
      source.read(pos, dst, n);
      return;
    }
    constexpr size_t pair_size = Blocks::pair_size;
    const Size first = pos / pair_size, last = (pos + n - 1) / pair_size;
    const Size start = first * 2;
    const Size end = std::min<Size>(sizes[level - 1], (last + 1) * 2);
    Bytes parents(static_cast<size_t>(end - start));
    read_level(level - 1, start, parents.data(), parents.size());
    size_t skip = static_cast<size_t>(pos % pair_size);
    std::array<Byte, pair_size> temp{};
    for (size_t i = 0; i < parents.size(); i += 2) {
      const bool two = i + 1 < parents.size();
      const size_t width = two ? pair_size : 290;
      const size_t take = std::min(n, width - skip);
      Byte *target = !skip && take == width ? dst : temp.data();
      if (two)
        blocks.pair(parents[i], parents[i + 1], target);
      else
        std::memcpy(target, blocks.aligned[parents[i]].data(), width);
      if (start + i + (two ? 2 : 1) == sizes[level - 1])
        target[two ? 289 : 0] |= two ? 0x10 : 1;
      if (target != dst)
        std::memcpy(dst, target + skip, take);
      dst += take;
      n -= take;
      skip = 0;
    }
  }

public:
  std::vector<Size> sizes;
  Size total;
  Archive(const fs::path &path, unsigned layers, bool estimate = false)
      : source(path) {
    sizes.push_back(source.size);
    if (source.size) {
      for (unsigned i = 0; i < layers; ++i)
        sizes.push_back(next_layer(sizes.back()));
    }
    framing(path, sizes, 1, estimate ? 0 : source.crc(), prefix, suffix);
    total =
        checked_add(checked_add(prefix.size(), sizes.back()), suffix.size());
  }
  void verify() const { source.verify(); }
  size_t read(Size pos, Byte *dst, size_t requested) const {
    if (pos >= total)
      return 0;
    size_t size = static_cast<size_t>(std::min<Size>(requested, total - pos)),
           left = size;
    if (pos < prefix.size()) {
      size_t n = std::min<size_t>(left, prefix.size() - pos);
      std::memcpy(dst, prefix.data() + pos, n);
      pos += n;
      dst += n;
      left -= n;
    }
    Size tail = prefix.size() + sizes.back();
    if (left && pos < tail) {
      size_t n = static_cast<size_t>(std::min<Size>(left, tail - pos));
      read_level(static_cast<unsigned>(sizes.size() - 1), pos - prefix.size(),
                 dst, n);
      pos += n;
      dst += n;
      left -= n;
    }
    if (left)
      std::memcpy(dst, suffix.data() + (pos - tail), left);
    return size;
  }
};
} // namespace inflate7z
