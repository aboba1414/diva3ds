#pragma once
#include "tex.h"
#include <string.h>
// Framebuffer columns are contiguous. Skip conversion for transparent 8x8
// tiles.
static inline void hud_pack_from(unsigned start, uint32_t *out, const uint16_t *src,
                            const uint8_t *ui, const uint8_t *fx) {
  for (unsigned ty = start; ty < 240; ty += 8)
    for (unsigned tx = 0; tx < 400; tx += 8) {
      uint32_t *tile = out + tex_offset(512, tx, ty);
      unsigned base = 240 * tx + 232 - ty;
      unsigned mask = 0;
      if (!ui) {
        for (unsigned x = 0; x < 8; x++) {
          uint32_t c[4];
          memcpy(c, src + base + 240 * x, 16);
          mask |= c[0] | c[1] | c[2] | c[3];
        }
        if (!mask) {
          if (fx) {
            for (unsigned x = 0; x < 8; x++) {
              uint32_t a[2];
              memcpy(a, fx + base + 240 * x, 8);
              mask |= a[0] | a[1];
            }
          }
          if (!mask) {
            memset(tile, 0, 256);
            continue;
          }
        }
      } else {
        for (unsigned x = 0; x < 8; x++) {
          uint32_t a[2];
          memcpy(a, ui + base + 240 * x, 8);
          mask |= a[0] | a[1];
        }
        if (!mask && fx) {
          for (unsigned x = 0; x < 8; x++) {
            uint32_t a[2];
            memcpy(a, fx + base + 240 * x, 8);
            mask |= a[0] | a[1];
          }
        }
        if (!mask) {
          memset(tile, 0, 256);
          continue;
        }
      }
      static const unsigned morton[8] = {0, 1, 4, 5, 16, 17, 20, 21};
      for (unsigned x = 0; x < 8; x++)
        for (unsigned y = 0; y < 8; y++) {
          unsigned idx = base + 240 * x + 7 - y;
          unsigned p = src[idx], a = ui ? ui[idx] : (p ? 255 : 0);
          if (fx) {
            uint8_t fa = fx[idx];
            if (fa)
              a = fa;
          }
          tile[morton[x] + 2 * morton[y]] = ((p & 0xf800u) << 16) |
                                            ((p & 0x7e0u) << 13) |
                                            ((p & 31u) << 11) | a;
        }
    }
}

static inline void hud_pack(uint32_t *out,const uint16_t *src,const uint8_t *ui,const uint8_t *fx) {
  hud_pack_from(0,out,src,ui,fx);
}
