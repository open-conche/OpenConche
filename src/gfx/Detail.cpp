#include "gfx/Detail.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace choco::gfx {

ImageData boxReduce(const ImageData& img, int f) {
  ImageData out;
  if (f < 1 || img.width <= 0 || img.height <= 0 || img.width % f != 0 || img.height % f != 0) return out;
  out.width = img.width / f;
  out.height = img.height / f;
  out.rgba.resize(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height) * 4);
  const std::uint32_t n = static_cast<std::uint32_t>(f * f);
  for (int y = 0; y < out.height; ++y) {
    for (int x = 0; x < out.width; ++x) {
      std::uint32_t r = 0, g = 0, b = 0, a = 0;
      for (int dy = 0; dy < f; ++dy) {
        for (int dx = 0; dx < f; ++dx) {
          const std::uint8_t* p = &img.rgba[(static_cast<std::size_t>(y * f + dy) * static_cast<std::size_t>(img.width) +
                                             static_cast<std::size_t>(x * f + dx)) * 4];
          r += p[0] * p[3];
          g += p[1] * p[3];
          b += p[2] * p[3];
          a += p[3];
        }
      }
      std::uint8_t* o = &out.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) + static_cast<std::size_t>(x)) * 4];
      if (a == 0) {
        o[0] = o[1] = o[2] = o[3] = 0;
        continue;
      }
      o[0] = static_cast<std::uint8_t>((r + a / 2) / a);  // sum(c*a) / sum(a): the coverage-weighted straight colour
      o[1] = static_cast<std::uint8_t>((g + a / 2) / a);
      o[2] = static_cast<std::uint8_t>((b + a / 2) / a);
      o[3] = static_cast<std::uint8_t>((a + n / 2) / n);
    }
  }
  return out;
}

double pairDifference(const ImageData& small, const ImageData& big) {
  if (small.width <= 0 || small.height <= 0 || big.width % small.width != 0 || big.height % small.height != 0 ||
      big.width / small.width != big.height / small.height || big.width < small.width)
    return std::numeric_limits<double>::max();
  const ImageData red = boxReduce(big, big.width / small.width);
  const std::size_t n = static_cast<std::size_t>(small.width) * static_cast<std::size_t>(small.height);
  double sum = 0;
  std::size_t covered = 0;
  for (std::size_t i = 0; i < n; ++i) {
    const std::uint8_t* s = &small.rgba[i * 4];
    const std::uint8_t* b = &red.rgba[i * 4];
    if (s[3] == 0 && b[3] == 0) continue;
    ++covered;
    for (int c = 0; c < 3; ++c) sum += std::abs(s[c] * s[3] / 255.0 - b[c] * b[3] / 255.0);
    sum += std::abs(static_cast<int>(s[3]) - static_cast<int>(b[3]));
  }
  return covered ? sum / (static_cast<double>(covered) * 4.0) : 0.0;
}

std::size_t pickDetail(const Texture& tex, RectF src, RectF dst, PointF scale) {
  if (tex.detailCount() == 0 || tex.width() <= 0 || tex.height() <= 0) return 0;
  const float tw = static_cast<float>(tex.width()), th = static_cast<float>(tex.height());
  const bool whole = src.w <= 0 || src.h <= 0 || (src.x == 0 && src.y == 0 && src.w == tw && src.h == th);
  if (!whole) return 0;
  // At an output scale of 1 the picture is the original's, whatever size a script gives it.
  if (!(std::max(scale.x, scale.y) > 1.0f + 1.0f / 64.0f)) return 0;
  const float ratio = std::max(std::abs(dst.w) * scale.x / tw, std::abs(dst.h) * scale.y / th);
  if (!(ratio > 1.0f + 1.0f / 64.0f)) return 0;
  std::size_t best = 0;
  for (std::size_t i = 1; i <= tex.detailCount(); ++i) {
    const Texture& l = tex.level(i);
    const float factor = static_cast<float>(l.pixelWidth()) / tw;
    best = i;
    if (factor >= ratio) break;
  }
  return best;
}

}  // namespace choco::gfx
