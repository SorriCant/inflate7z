#pragma once
#include "archive.hpp"
#include <map>
#include <numeric>

// Each nonempty BZip2 block emits exactly one byte. Length deltas always take
// the shortest path; only the order and shapes of complete prefix trees vary.
namespace inflate7z::bz {
struct Writer {
  Bytes data;
  unsigned count = 0;
  void put(unsigned value, unsigned width) {
    while (width) {
      if (!(count % 8))
        data.push_back(0);
      unsigned take = std::min(width, 8 - count % 8);
      width -= take;
      data.back() |= ((value >> width) & ((1u << take) - 1))
                     << (8 - count % 8 - take);
      count += take;
    }
  }
};
inline uint32_t byte_crc(Byte value) {
  uint32_t crc = 0xffffffffu ^ (uint32_t(value) << 24);
  for (int i = 0; i < 8; ++i)
    crc = (crc << 1) ^ (crc >> 31 ? 0x04c11db7u : 0);
  return ~crc;
}
struct Table {
  Bytes lengths;
  unsigned variation = 0;
  explicit Table(Bytes l) : lengths(std::move(l)) {
    for (size_t i = 1; i < lengths.size(); ++i)
      variation += std::abs(int(lengths[i]) - int(lengths[i - 1]));
  }
  void describe(Writer &w) const {
    int current = lengths.front();
    w.put(current, 5);
    for (int n : lengths) {
      while (current < n) {
        w.put(2, 2);
        ++current;
      }
      while (current > n) {
        w.put(3, 2);
        --current;
      }
      w.put(0, 1);
    }
  }
  void symbol(Writer &w, unsigned index) const {
    unsigned depth = lengths[index], code = 0;
    for (unsigned i = 0; i < lengths.size(); ++i) {
      unsigned n = lengths[i];
      if (n < depth)
        code += 1u << (depth - n);
      else if (n == depth && i < index)
        ++code;
    }
    w.put(code, depth);
  }
};
struct Alphabet {
  unsigned groups;
  std::vector<Table> tables;
  std::vector<int> unique;
  // previous[count][sum] names the last table making this variation sum.
  std::array<std::vector<int>, 6> previous;
  explicit Alphabet(unsigned groups) : groups(groups) {
    unsigned n = 16 * groups + 2;
    unsigned depth = 0;
    while ((2u << depth) <= n)
      ++depth;
    Bytes balanced(n, depth + 1);
    std::fill_n(balanced.begin(), (2u << depth) - n, depth);
    auto rotations = [&](Bytes l) {
      for (unsigned shift : {0u, 1u, 2u, 3u, 5u, 7u, 13u, 65u, 127u, 253u}) {
        auto r = l;
        std::rotate(r.begin(), r.begin() + shift % n, r.end());
        tables.emplace_back(std::move(r));
      }
    };
    rotations(balanced);
    // Balanced trees with long/short lengths interleaved span the smaller
    // widths.
    for (unsigned shortCount = 0; shortCount < n / 8; ++shortCount) {
      int medium = int((2u << depth) - n) - 3 * int(shortCount);
      if (medium < 0)
        break;
      Bytes l(shortCount, depth - 1);
      l.insert(l.end(), medium, depth);
      l.resize(n, depth + 1);
      rotations(l);
      Bytes zig;
      unsigned lo = 0, hi = n;
      while (lo < hi) {
        zig.push_back(l[lo++]);
        if (lo < hi)
          zig.push_back(l[--hi]);
      }
      rotations(zig);
    }
    if (groups == 16) {
      Bytes lows(3, 6);
      lows.insert(lows.end(), 121, 7);
      for (Byte k = 8; k <= 12; ++k)
        lows.push_back(k);
      Bytes highs(129, 20);
      highs.back() = 13;
      for (unsigned mix = 0; mix <= 129; ++mix) {
        Bytes l;
        for (unsigned i = 0; i < mix; ++i) {
          l.push_back(lows[i]);
          l.push_back(highs[i]);
        }
        l.insert(l.end(), lows.begin() + mix, lows.end());
        l.insert(l.end(), highs.begin() + mix, highs.end());
        rotations(l);
      }
      for (Byte endpoint : {12, 8, 10}) {
        auto remaining = lows;
        remaining.erase(
            std::find(remaining.begin(), remaining.end(), endpoint));
        Bytes l{Byte(endpoint == 10 ? 13 : endpoint)};
        for (Byte k : remaining) {
          l.push_back(endpoint == 10 ? k : 20);
          l.push_back(endpoint == 10 ? 20 : k);
        }
        l.push_back(endpoint == 10 ? 10 : 13);
        rotations(l);
      }
    }
    std::map<unsigned, int> distinct;
    for (unsigned i = 0; i < tables.size(); ++i)
      distinct.emplace(tables[i].variation, i);
    for (auto p : distinct)
      unique.push_back(p.second);
    previous[0] = {0};
    for (unsigned c = 1; c <= 5; ++c) {
      auto &v = previous[c];
      const auto &prev = previous[c - 1];
      v.assign(prev.size() + distinct.rbegin()->first, -1);
      for (int t : unique) {
        unsigned delta = tables[t].variation;
        for (unsigned j = 0; j < prev.size(); ++j)
          if (prev[j] >= 0 && v[j + delta] < 0)
            v[j + delta] = t;
      }
    }
  }
  bool make(Byte byte, unsigned width, Bytes &out) const {
    unsigned raw = byte % (groups * 16), symbol = raw ? raw + 1 : 0,
             end = groups * 16 + 1;
    unsigned fixed = 48 + 32 + 1 + 24 + 16 + groups * 16 + 3 + 15;
    for (unsigned g = 2; g <= 6; ++g) {
      auto &v = previous[g - 1];
      int budget = int(width * 8) - int(fixed + g * (5 + end + 1));
      if (budget < 0 ||
          budget >
              int(2 * (v.size() - 1 + tables[unique.back()].variation) + 48))
        continue;
      for (unsigned t = 0; t < tables.size(); ++t) {
        auto &sel = tables[t];
        int spare = budget - int(2 * sel.variation + sel.lengths[symbol] +
                                 sel.lengths[end]);
        for (unsigned index = 0; index < g; ++index) {
          int diff = spare - int(index + 1);
          if (diff < 0 || diff % 2 || unsigned(diff / 2) >= v.size() ||
              v[diff / 2] < 0)
            continue;
          std::array<int, 6> layout{};
          layout[index] = t;
          unsigned left = g - 1, sum = diff / 2;
          for (unsigned j = 0; j < g; ++j)
            if (j != index) {
              int table = previous[left--][sum];
              layout[j] = table;
              sum -= tables[table].variation;
            }
          Writer w;
          w.put(0x314159, 24);
          w.put(0x265359, 24);
          w.put(byte_crc(byte), 32);
          w.put(0, 1);
          w.put(0, 24);
          unsigned mask = ((1u << groups) - 1)
                          << (16 - groups - (byte / 16 / groups) * groups);
          w.put(mask, 16);
          for (unsigned i = 0; i < groups; ++i)
            w.put(65535, 16);
          w.put(g, 3);
          w.put(1, 15);
          w.put((1u << (index + 1)) - 2, index + 1);
          for (unsigned j = 0; j < g; ++j)
            tables[layout[j]].describe(w);
          sel.symbol(w, symbol);
          sel.symbol(w, end);
          if (w.count != width * 8)
            throw std::logic_error("block width mismatch");
          out = std::move(w.data);
          return true;
        }
      }
    }
    return false;
  }
};
inline Bytes block(Byte byte, unsigned width) {
  Bytes out;
  if (width < 200) {
    static const Alphabet small(1);
    if (small.make(byte, width, out))
      return out;
  }
  if (width < 600) {
    static const Alphabet medium(4);
    if (medium.make(byte, width, out))
      return out;
  }
  static const Alphabet full(16);
  if (full.make(byte, width, out))
    return out;
  throw std::logic_error("unreachable block width " + std::to_string(width) +
                         " for byte " + std::to_string(byte));
}
} // namespace inflate7z::bz
