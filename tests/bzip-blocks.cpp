// Emit complete streams to an independent BZip2 decoder, one per integral
// width.
#include "../src/bzip_blocks.hpp"
#include <cstdio>
#ifdef _WIN32
#include <io.h>
#endif
using namespace inflate7z;
int main() {
#ifdef _WIN32
  _setmode(_fileno(stdout), _O_BINARY);
#endif
  for (unsigned w = 27; w <= 5223; ++w) {
    if (std::fwrite("BZh1", 1, 4, stdout) != 4)
      return 1;
    uint32_t crc = 0;
    for (unsigned byte = 0; byte < 256; ++byte) {
      auto b = bz::block(byte, w);
      if (std::fwrite(b.data(), 1, b.size(), stdout) != b.size())
        return 1;
      crc = ((crc << 1) | (crc >> 31)) ^ bz::byte_crc(byte);
    }
    Byte tail[] = {0x17,
                   0x72,
                   0x45,
                   0x38,
                   0x50,
                   0x90,
                   Byte(crc >> 24),
                   Byte(crc >> 16),
                   Byte(crc >> 8),
                   Byte(crc)};
    if (std::fwrite(tail, 1, sizeof tail, stdout) != sizeof tail)
      return 1;
  }
}
