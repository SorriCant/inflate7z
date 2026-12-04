#pragma once
#include "bzip_blocks.hpp"
#include "target.hpp"

namespace inflate7z::bz {
class StreamLayer {
  Size extra, position = 0, length;
  unsigned width;
  uint32_t checksum = 0;
  std::array<std::array<Bytes, 256>, 2> cache;

public:
  StreamLayer(Size input, Size stream)
      : extra((stream - 14) % input), length(input),
        width(static_cast<unsigned>((stream - 14) / input)) {}
  const Bytes &accept(Byte byte) {
    unsigned plus = position++ < extra;
    auto &b = cache[plus][byte];
    if (b.empty())
      b = block(byte, width + plus);
    checksum = ((checksum << 1) | (checksum >> 31)) ^ byte_crc(byte);
    return b;
  }
  Bytes finish() const {
    if (position != length)
      throw std::logic_error("layer length mismatch");
    return {0x17,
            0x72,
            0x45,
            0x38,
            0x50,
            0x90,
            Byte(checksum >> 24),
            Byte(checksum >> 16),
            Byte(checksum >> 8),
            Byte(checksum)};
  }
};
template <class Sink>
void write(Input &input, const fs::path &path, const target::Plan &plan,
           Sink sink) {
  Bytes prefix, suffix;
  framing(path, plan.sizes, 2, input.crc(), prefix, suffix);
  sink(prefix.data(), prefix.size());
  std::vector<StreamLayer> layers;
  layers.reserve(plan.sizes.size() - 1);
  for (size_t i = 1; i < plan.sizes.size(); ++i)
    layers.emplace_back(plan.sizes[i - 1], plan.sizes[i]);
  auto emit = [&](auto &self, size_t i, const Byte *data, size_t n) -> void {
    if (i == layers.size()) {
      sink(data, n);
      return;
    }
    for (size_t k = 0; k < n; ++k) {
      const auto &b = layers[i].accept(data[k]);
      self(self, i + 1, b.data(), b.size());
    }
  };
  const Byte header[] = {'B', 'Z', 'h', '1'};
  for (size_t i = layers.size(); i > 0; --i)
    emit(emit, i, header, 4);
  Bytes buf(65536);
  for (Size pos = 0; pos < input.size;) {
    size_t n = std::min<Size>(buf.size(), input.size - pos);
    input.read(pos, buf.data(), n);
    emit(emit, 0, buf.data(), n);
    pos += n;
  }
  for (size_t i = 0; i < layers.size(); ++i) {
    auto tail = layers[i].finish();
    emit(emit, i + 1, tail.data(), tail.size());
  }
  input.verify();
  sink(suffix.data(), suffix.size());
}
} // namespace inflate7z::bz
