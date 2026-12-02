#pragma once

#include <cstddef>

#include "gfx/Image.h"
#include "gfx/Texture.h"
#include "gfx/Types.h"

namespace choco::gfx {

// Helpers of the hi-res item pictures (docs/design/hires-items.md): the pair test, the 2x step and the level picker.

// The largest pair difference at which a `_big` file still counts as the same picture as its small file.
inline constexpr double kDetailMaxDifference = 24.0;

// `img` reduced by a whole factor (width and height must be multiples of it) with a box average over premultiplied colour;
// the result is straight alpha again. An empty image if the sizes do not divide.
ImageData boxReduce(const ImageData& img, int factor);

// Mean absolute channel difference, 0..255, between `small` and `big` reduced to its size, over the pixels either covers
// (alpha > 0). Colour is compared premultiplied, so the colour of a transparent pixel does not matter. The big image's size
// must be a whole multiple of the small one's on both axes with the same factor; otherwise (or with no covered pixel) the
// answer is 0 for no pixel and a huge number for a mismatch of size.
double pairDifference(const ImageData& small, const ImageData& big);

// Which level of `tex` to draw (0 = the texture, i >= 1 = tex.details()[i - 1]) for a draw of `src` into `dst` when the
// output is `scale` times the logical size. A pure function.
std::size_t pickDetail(const Texture& tex, RectF src, RectF dst, PointF scale);

}  // namespace choco::gfx
