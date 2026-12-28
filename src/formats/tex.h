#pragma once
#include "cpk.h"
// PICA RGBA8 (ABGR bytes), padded to powers of two, bottom row first.
typedef struct {
  unsigned w, h, pw, ph;
  uint32_t *pixels;
} Texture;
bool tex_open(Texture *t, Cpk *archive, const char *name);
void tex_free(Texture *t);
bool tex_open_heap(Texture *t, Cpk *archive, const char *name);
void tex_free_heap(Texture *t);
static inline unsigned tex_offset(unsigned stride, unsigned x, unsigned y) {
  unsigned u = (x & 1) | ((x & 2) << 1) | ((x & 4) << 2);
  unsigned v = (y & 1) | ((y & 2) << 1) | ((y & 4) << 2);
  return (y & ~7u) * stride + (x & ~7u) * 8 + u + 2 * v;
}
static inline uint32_t tex_get(const Texture *t, unsigned x, unsigned y) {
  return t->pixels[tex_offset(t->pw, x, t->ph - 1 - y)];
}
