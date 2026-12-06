// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef NS2XZILLA_GLASS_PIXELS_H
#define NS2XZILLA_GLASS_PIXELS_H
#include <math.h>

#define ZG_FONT_EM 20.0f

static inline int zg_font_pixels(float logical_size, float output_scale) {
  const float px = ZG_FONT_EM * logical_size * output_scale;
  return (int)lroundf(fminf(128.0f, fmaxf(4.0f, px)));
}

static inline float zg_snap(float pixel, float output_scale) {
  return roundf(pixel) / output_scale;
}

/* Size in drawable pixels, before rotating; present 1:1, not from 960x544. */
static inline void zg_rotation_target(int w,int h,int quarter_turns,int *tw,int *th,float *scale) {
  *scale=fminf(w/960.0f,h/544.0f);
  *tw=(int)ceilf((quarter_turns%2?544:960)*(*scale)-0.0005f);
  *th=(int)ceilf((quarter_turns%2?960:544)*(*scale)-0.0005f);
}
#endif
