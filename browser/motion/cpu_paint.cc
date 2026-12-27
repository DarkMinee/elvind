// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/motion/cpu_paint.h"

#include <cmath>

#include "cc/paint/paint_canvas.h"
#include "cc/paint/paint_image.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/scoped_canvas.h"

namespace elvind::motion {

void PaintOnCpu(gfx::Canvas* canvas,
                const gfx::Rect& area,
                base::FunctionRef<void(gfx::Canvas*)> paint) {
  if (area.IsEmpty()) {
    return;
  }
  const float scale = canvas->image_scale();
  // Whole pixels, so that the image is copied as it is.
  const float x = std::round(area.x() * scale);
  const float y = std::round(area.y() * scale);
  gfx::Canvas memory(area.size(), scale, /*is_opaque=*/false);
  memory.sk_canvas()->translate(-x / scale, -y / scale);
  paint(&memory);

  gfx::ScopedCanvas scoped(canvas);
  canvas->sk_canvas()->scale(1 / scale, 1 / scale);
  canvas->sk_canvas()->drawImage(
      cc::PaintImage::CreateFromBitmap(memory.GetBitmap()), x, y);
}

}  // namespace elvind::motion
