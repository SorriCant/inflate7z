#pragma once
#include "archive.hpp"
#include <cctype>
#include <sstream>

namespace inflate7z::target {
constexpr unsigned minimum = 27, maximum = 5223;
inline Size boundary(Size n, unsigned width) {
  return n > (UINT64_MAX - 14) / width ? UINT64_MAX : n * width + 14;
}
inline Size distance(Size a, Size b) { return a > b ? a - b : b - a; }
inline Size clamp(Size x, Size lo, Size hi) {
  return std::max(lo, std::min(x, hi));
}

// Exact decimal multiplication followed by rounding to the nearest whole byte.
// This avoids platform-dependent floating point at the 64-bit size boundary.
inline Size scaled(Size base, const std::string &text) {
  if (text.empty() || text.size() > 96)
    throw std::invalid_argument("invalid positive decimal");
  std::string digits;
  size_t dot = text.find('.');
  for (size_t i = 0; i < text.size(); ++i) {
    if (i == dot)
      continue;
    if (text[i] < '0' || text[i] > '9')
      throw std::invalid_argument("invalid decimal: " + text);
    digits += text[i];
  }
  if (digits.find_first_not_of('0') == std::string::npos)
    throw std::invalid_argument("target must be positive");
  auto factor = std::to_string(base);
  std::vector<unsigned> result(digits.size() + factor.size());
  for (size_t i = 0; i < digits.size(); ++i)
    for (size_t j = 0; j < factor.size(); ++j)
      result[i + j + 1] += (digits[i] - '0') * (factor[j] - '0');
  for (size_t i = result.size() - 1; i > 0; --i) {
    result[i - 1] += result[i] / 10;
    result[i] %= 10;
  }
  size_t decimals = dot == std::string::npos ? 0 : text.size() - 1 - dot;
  size_t whole = result.size() - decimals;
  Size n = 0;
  for (size_t i = 0; i < whole; ++i) {
    if (n > (UINT64_MAX - result[i]) / 10)
      throw std::overflow_error("target exceeds uint64");
    n = n * 10 + result[i];
  }
  return checked_add(n, decimals && result[whole] >= 5);
}
inline Size parse_size(std::string s) {
  s.erase(std::remove(s.begin(), s.end(), ' '), s.end());
  auto i = s.find_first_not_of(".0123456789");
  auto unit = i == std::string::npos ? std::string() : s.substr(i);
  Size scale = 1;
  if (!unit.empty() && unit != "B") {
    auto n = std::string("KMGTPE").find(unit[0]);
    if (n == std::string::npos ||
        (unit.substr(1) != "B" && unit.substr(1) != "iB"))
      throw std::invalid_argument("use B, KB, MB, GB or IEC units such as MiB");
    for (size_t k = 0; k <= n; ++k)
      scale *= unit.size() == 3 ? 1024 : 1000;
  }
  return scaled(scale, s.substr(0, i));
}
struct Plan {
  std::vector<Size> sizes;
  Size total = 0, requested = 0;
  bool by_layer = false;
};
inline Size archive_size(const fs::path &path, const std::vector<Size> &sizes) {
  Bytes a, b;
  framing(path, sizes, 2, 0, a, b);
  return checked_add(sizes.back(), a.size() + b.size());
}
inline Plan make(const fs::path &path, Size input, const std::string &mode,
                 const std::string &value) {
  Plan best;
  best.sizes = {input};
  if (mode == "--layers") {
    if (!input)
      throw std::invalid_argument("an empty file has no layer ratio");
    best.by_layer = true;
    size_t start = 0;
    while (true) {
      auto comma = value.find(',', start);
      auto token = value.substr(start, comma - start);
      if (best.sizes.size() > 64)
        throw std::invalid_argument("too many layers");
      Size n = best.sizes.back();
      if (n > (UINT64_MAX - 14) / minimum)
        throw std::overflow_error("layer exceeds uint64");
      Size wish = !token.empty() && token.front() == '@'
                      ? parse_size(token.substr(1))
                      : scaled(n, token);
      best.sizes.push_back(
          clamp(wish, boundary(n, minimum), boundary(n, maximum)));
      if (comma == std::string::npos)
        break;
      start = comma + 1;
    }
    best.total = best.requested = archive_size(path, best.sizes);
    return best;
  }
  if (mode != "--size" && mode != "--ratio")
    throw std::invalid_argument("unknown target mode");
  if (!input && mode == "--ratio")
    throw std::invalid_argument("an empty file has no final ratio");
  best.requested = mode == "--size" ? parse_size(value) : scaled(input, value);
  if (!input) {
    best.total = archive_size(path, best.sizes);
    return best;
  }

  // All integer stream sizes in [27*n+14,5223*n+14] have a construction.
  // Choose the smallest feasible intermediate streams, then account for the
  // variable-length 7z fields when inverting the complete archive size.
  std::vector<Size> lo{input}, hi{input};
  bool found = false;
  for (unsigned depth = 1; depth <= 64; ++depth) {
    if (lo.back() > (UINT64_MAX - 14) / minimum)
      break;
    lo.push_back(boundary(lo.back(), minimum));
    hi.push_back(boundary(hi.back(), maximum));
    auto candidate = [&](Size payload) {
      auto sizes = lo;
      sizes.back() = payload;
      for (unsigned k = depth; k > 1; --k) {
        Size data = sizes[k] - 14;
        sizes[k - 1] =
            std::max(lo[k - 1], data / maximum + Size(data % maximum != 0));
      }
      return sizes;
    };
    auto consider = [&](Size payload) {
      auto sizes = candidate(payload);
      Size total;
      try {
        total = archive_size(path, sizes);
      } catch (const std::overflow_error &) {
        return;
      }
      // A pack-size varint can jump by one byte. A different feasible
      // intermediate stream may supply that byte through its own size field.
      if (total < best.requested && depth > 1 &&
          best.requested - total <= 8 * depth) {
        for (unsigned pass = 0; pass < depth && total < best.requested;
             ++pass) {
          bool changed = false;
          for (unsigned k = depth - 1; k > 0 && total < best.requested; --k) {
            Size cap = std::min(boundary(sizes[k - 1], maximum),
                                (sizes[k + 1] - 14) / minimum);
            Size old = sizes[k], lower = old, upper = cap;
            while (lower < upper) {
              Size delta = upper - lower;
              Size mid = lower + delta / 2 + delta % 2;
              sizes[k] = mid;
              Size trial;
              try {
                trial = archive_size(path, sizes);
              } catch (const std::overflow_error &) {
                upper = mid - 1;
                continue;
              }
              if (trial <= best.requested)
                lower = mid;
              else
                upper = mid - 1;
            }
            sizes[k] = lower;
            changed |= lower != old;
            total = archive_size(path, sizes);
          }
          if (!changed)
            break;
        }
      }
      if (!found || distance(total, best.requested) <
                        distance(best.total, best.requested)) {
        best.total = total;
        best.sizes = std::move(sizes);
        found = true;
      }
    };
    Size left = lo.back(),
         right = std::min(hi.back(), std::max(best.requested, left));
    while (left < right) {
      Size mid = left + (right - left) / 2;
      Size total;
      try {
        total = archive_size(path, candidate(mid));
      } catch (const std::overflow_error &) {
        total = UINT64_MAX;
      }
      if (total >= best.requested)
        right = mid;
      else
        left = mid + 1;
    }
    consider(left);
    if (left > lo.back())
      consider(left - 1);
    if ((found && best.total == best.requested) || lo.back() >= best.requested)
      break;
  }
  if (!found)
    throw std::overflow_error("no representable archive size");
  return best;
}
} // namespace inflate7z::target
