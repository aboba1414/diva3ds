#include "tex.h"
#include <png.h>
#include <stdlib.h>
#ifdef __3DS__
#include <3ds.h>
#define alloc_pixels linearAlloc
#define release_pixels linearFree
#else
#define alloc_pixels malloc
#define release_pixels free
#endif
static unsigned padded(unsigned n) {
  unsigned p = 8;
  while (p < n)
    p *= 2;
  return p;
}
void tex_free(Texture *t) {
  if (t->pixels)
    release_pixels(t->pixels);
  *t = (Texture){0};
}
void tex_free_heap(Texture *t) {
  if (t->pixels)
    free(t->pixels);
  *t = (Texture){0};
}
static bool tex_open_impl(Texture *t, Cpk *archive, const char *name,
                          bool use_heap) {
  const CpkEntry *e = cpk_find(archive, name);
  if (!e || !e->size || e->size > 2 * 1024 * 1024)
    return false;
  unsigned char *data = malloc(e->size);
  uint32_t *rgba = NULL;
  png_image im = {.version = PNG_IMAGE_VERSION};
  bool ok = false;
  if (!data || !cpk_extract(archive, e, data, e->size, NULL, 0) ||
      !png_image_begin_read_from_memory(&im, data, e->size) || im.width > 512 ||
      im.height > 512)
    goto cleanup;
  im.format = PNG_FORMAT_ABGR;
  rgba = malloc(PNG_IMAGE_SIZE(im));
  if (!rgba || !png_image_finish_read(&im, NULL, rgba, 0, NULL))
    goto cleanup;
  unsigned pw = padded(im.width), ph = padded(im.height);
  uint32_t *out = use_heap ? (uint32_t *)malloc(pw * ph * 4)
                           : alloc_pixels(pw * ph * 4);
  if (!out)
    goto cleanup;
  for (unsigned y = 0; y < ph; y++)
    for (unsigned x = 0; x < pw; x++)
      out[tex_offset(pw, x, ph - 1 - y)] =
          x < im.width && y < im.height ? rgba[y * im.width + x] : 0;
#ifdef __3DS__
  if (!use_heap)
    GSPGPU_FlushDataCache(out, pw * ph * 4);
#endif
  *t = (Texture){im.width, im.height, pw, ph, out};
  ok = true;
cleanup:
  png_image_free(&im);
  free(data);
  free(rgba);
  return ok;
}
// Caller supplies an empty texture. No persistent decompression workspace.
bool tex_open(Texture *t, Cpk *archive, const char *name) {
  return tex_open_impl(t, archive, name, false);
}
bool tex_open_heap(Texture *t, Cpk *archive, const char *name) {
  return tex_open_impl(t, archive, name, true);
}
