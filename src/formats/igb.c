#include "igb.h"
#include "probe.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef __3DS__
#include <3ds.h>
#define alloc_tex linearAlloc
#else
#define alloc_tex malloc
#endif
// Extend's little-endian Alchemy v9 layout. Object data can be unaligned.
typedef const uint8_t *Bytes;
typedef struct {
  Bytes p;
  unsigned len;
  const char *type;
} Obj;
typedef struct {
  Obj *obj;
  const char **names;
  int *material;
  unsigned count, nn;
  int root, base, visited;
  Scene *scene;
} File;
typedef struct {
  float m[16];
  unsigned tex, joint, map[8], weights, field_id, blend;
  bool world_joint;
} State;
static unsigned word(Bytes p) {
  return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
}
static float real(Bytes p) {
  float v;
  memcpy(&v, p, 4);
  return v;
}
static int16_t read_i16(Bytes p) { return (int16_t)(p[0] | (p[1] << 8)); }
static Obj obj(File *f, unsigned i) {
  return i < f->count ? f->obj[i] : (Obj){0};
}
static bool is(Obj o, const char *name) {
  return o.type && !strcmp(o.type, name);
}
static unsigned field(Obj o, unsigned i) {
  return i < o.len / 4 ? word(o.p + 4 * i) : UINT32_MAX;
}
static Obj ref(File *f, Obj o, unsigned i) { return obj(f, field(o, i)); }
static unsigned item(File *f, Obj list, unsigned i) {
  return i < field(list, 0) ? field(ref(f, list, 2), i) : UINT32_MAX;
}
static bool parse(File *f, Bytes b, size_t n) {
  if (n < 56 || n > 8 * 1024 * 1024 || word(b + 40) != 0xfada ||
      word(b + 44) != 0xf0000009)
    return false;
  unsigned p = 48, nn = word(b + 52), nc = word(b + 12), nd = word(b + 4);
  if (nn > 4096 || nc > 512 || nd > 8192 || word(b + 48) > n - 48)
    return false;
  unsigned end = p + word(b + 48);
  p += 8;
  f->nn = nn;
  if (nn) {
    f->names = calloc(nn, sizeof *f->names);
    if (!f->names)
      return false;
  }
  for (unsigned i = 0; i < nn; i++) {
    if (p + 4 > end)
      return false;
    unsigned l = word(b + p);
    p += 4;
    if (!l) {
      f->names[i] = "";
      continue;
    }
    if (l > end - p || !memchr(b + p, 0, l))
      return false;
    f->names[i] = (const char *)b + p;
    p += l;
  }
  if (p != end || word(b + 32) > n - p)
    return false;
  p += word(b + 32);
  if (p + 4 > n || word(b + p) > n - p)
    return false;
  p += word(b + p);
  if (word(b + 8) > n - p || 24 * nc > word(b + 8))
    return false;
  end = p + word(b + 8);
  const char *classes[512];
  unsigned q = p + 24 * nc;
  for (unsigned i = 0; i < nc; i++, p += 24) {
    unsigned l = word(b + p), fields = word(b + p + 12);
    if (!l || l > end - q || !memchr(b + q, 0, l) || fields > (end - q - l) / 6)
      return false;
    classes[i] = (const char *)b + q;
    q += l + fields * 6;
  }
  if (q != end)
    return false;
  p = end;
  for (int i = 0; i < 2; i++) {
    if (p + 4 > n || word(b + p) > n - p)
      return false;
    p += word(b + p);
  }
  if (word(b) > n - p)
    return false;
  end = p + word(b);
  unsigned *dirs = nd ? malloc(nd * sizeof *dirs) : NULL;
  if (nd && !dirs)
    return false;
  for (unsigned i = 0; i < nd; i++) {
    if (p + 16 > end || word(b + p + 4) < 16 || word(b + p + 4) > end - p) {
      free(dirs);
      return false;
    }
    dirs[i] = p;
    p += word(b + p + 4);
  }
  if (p != end || p + 8 > n) {
    free(dirs);
    return false;
  }
  unsigned count = word(b + p + 4);
  if (count > 32768 || word(b + p) != 8 + 2 * count || p + 12 + 2 * count > n) {
    free(dirs);
    return false;
  }
  f->obj = count ? calloc(count, sizeof *f->obj) : NULL;
  f->material = count ? malloc(count * sizeof *f->material) : NULL;
  if (count && (!f->obj || !f->material)) {
    free(dirs);
    return false;
  }
  q = p + 8;
  p += 12 + 2 * count;
  if (word(b + 16) > n - p) {
    free(dirs);
    return false;
  }
  unsigned mem = p + word(b + 16);
  end = mem;
  f->count = count;
  f->root = -1;
  bool ok = true;
  for (unsigned i = 0; i < count; i++, q += 2) {
    unsigned j = b[q] + 256 * b[q + 1];
    if (j >= nd) {
      ok = false;
      break;
    }
    Bytes d = b + dirs[j];
    unsigned k = word(d);
    if (k >= nc) {
      ok = false;
      break;
    }
    f->material[i] = -1;
    if (!strcmp(classes[k], "igMemoryDirEntry")) {
      unsigned l = word(d + 12);
      if (l > n - mem) {
        ok = false;
        break;
      }
      f->obj[i] = (Obj){b + mem, l, "memory"};
      mem += (l + 3) & ~3u;
      if (mem > n) {
        ok = false;
        break;
      }
    } else {
      if (strcmp(classes[k], "igObjectDirEntry") || p + 8 > end) {
        ok = false;
        break;
      }
      unsigned type = word(b + p), sz = word(b + p + 4);
      if (type >= nc || sz < 8 || sz > end - p) {
        ok = false;
        break;
      }
      Obj o = f->obj[i] = (Obj){b + p + 8, sz - 8, classes[type]};
      if (is(o, "igSkin") && f->root < 0)
        f->root = (int)field(o, 1);
      if (is(o, "igSceneInfo"))
        f->root = (int)field(o, 2);
      p += sz;
    }
  }
  free(dirs);
  return ok && mem == n && p == end;
}
static bool make_fallback_tex(File *f, unsigned i) {
  Scene *s = f->scene;
  if (s->nt >= MAX_TEX) {
    f->material[i] = s->nt ? (int)(s->nt - 1) : -1;
    return true;
  }
  uint32_t *dst = alloc_tex(4 * 8 * 8);
  if (!dst)
    return false;
  for (unsigned k = 0; k < 64; k++)
    dst[k] = 0xffffffffu;
  f->material[i] = (int)s->nt;
  s->tex[s->nt++] = (Texture){8, 8, 8, 8, dst};
  return true;
}
static bool image(File *f, unsigned i) {
  Scene *s = f->scene;
  Obj im = obj(f, i), pixels = ref(f, im, 11), clut = ref(f, im, 15),
      pal = ref(f, clut, 3);
  unsigned w = field(im, 0), h = field(im, 1), bpp = field(im, 16);
  if (s->nt >= MAX_TEX || w < 8 || w > 512 || h < 8 || h > 512 ||
      (w & (w - 1)) || (h & (h - 1)))
    return make_fallback_tex(f, i);
  uint32_t *dst = alloc_tex(4 * w * h);
  if (!dst)
    return false;
  if (bpp == 8 && field(clut, 0) == 7 && pixels.len >= w * h &&
      pal.len >= 1024) {
    for (unsigned y = 0; y < h; y++)
      for (unsigned x = 0; x < w; x++) {
        Bytes c = pal.p + 4 * pixels.p[y * w + x];
        dst[tex_offset(w, x, y)] = __builtin_bswap32(word(c));
      }
  } else if (bpp == 4 && field(clut, 0) == 7 && pixels.len >= (w * h) / 2 &&
             pal.len >= 4) {
    for (unsigned y = 0; y < h; y++)
      for (unsigned x = 0; x < w; x++) {
        unsigned byte = pixels.p[(y * w + x) >> 1];
        unsigned idx = (x & 1u) ? (byte >> 4) : (byte & 0x0fu);
        uint32_t col = 0xffffffffu;
        if (idx * 4u + 4u <= pal.len)
          col = __builtin_bswap32(word(pal.p + 4 * idx));
        dst[tex_offset(w, x, y)] = col;
      }
  } else if (bpp == 0 && pixels.len >= 4 * w * h) {
    for (unsigned y = 0; y < h; y++)
      for (unsigned x = 0; x < w; x++) {
        Bytes c = pixels.p + 4 * (y * w + x);
        dst[tex_offset(w, x, y)] = __builtin_bswap32(word(c));
      }
  } else {
    for (unsigned k = 0; k < w * h; k++)
      dst[k] = 0xffffffffu;
  }
  f->material[i] = (int)s->nt;
  s->tex[s->nt++] = (Texture){w, h, w, h, dst};
  return true;
}
static void transform(float *v, const float *m, bool inverse) {
  float x = v[0], y = v[1], z = v[2];
  if (inverse) {
    x -= m[12];
    y -= m[13];
    z -= m[14];
    for (int i = 0; i < 3; i++)
      v[i] = x * m[4 * i] + y * m[4 * i + 1] + z * m[4 * i + 2];
  } else
    for (int i = 0; i < 3; i++)
      v[i] = x * m[i] + y * m[4 + i] + z * m[8 + i] + m[12 + i];
}
static bool skeleton(File *f, Obj o) {
  Scene *s = f->scene;
  Obj list = ref(f, o, 2), m = ref(f, o, 3);
  unsigned n = field(o, 4);
  if (n > MAX_BONE - s->nb || m.len != 64 * n || field(list, 0) > 100)
    return false;
  f->base = s->nb;
  s->nb += n;
  for (unsigned i = 0; i < field(list, 0); i++) {
    Obj bone = obj(f, item(f, list, i));
    unsigned j = field(bone, 2);
    if (j == UINT32_MAX)
      continue;
    if (j >= n || field(bone, 0) >= f->nn)
      return false;
    Joint *t = &s->bones[f->base + j];
    snprintf(t->name, 32, "%s", f->names[field(bone, 0)]);
    Obj par = obj(f, item(f, list, field(bone, 1)));
    unsigned parent = field(par, 2);
    t->parent = parent < j ? f->base + (int)parent : -1;
    float mat[16];
    memcpy(mat, m.p + j * 64, 64);
    memset(t->origin, 0, sizeof t->origin);
    transform(t->origin, mat, true);
    memcpy(t->inv, mat, 64);
  }
  return true;
}
static unsigned align_up(unsigned v, unsigned a) {
  return (v + a - 1u) & ~(a - 1u);
}
static void decode_color(uint8_t out[4], Bytes p, unsigned col_type) {
  if (col_type == 7) {
    memcpy(out, p, 4);
  } else if (col_type == 4) {
    unsigned v = p[0] | ((unsigned)p[1] << 8);
    out[0] = (uint8_t)((v & 31u) * 255u / 31u);
    out[1] = (uint8_t)(((v >> 5) & 63u) * 255u / 63u);
    out[2] = (uint8_t)(((v >> 11) & 31u) * 255u / 31u);
    out[3] = 255;
  } else if (col_type == 5) {
    unsigned v = p[0] | ((unsigned)p[1] << 8);
    out[0] = (uint8_t)((v & 31u) * 255u / 31u);
    out[1] = (uint8_t)(((v >> 5) & 31u) * 255u / 31u);
    out[2] = (uint8_t)(((v >> 10) & 31u) * 255u / 31u);
    out[3] = (v & 0x8000u) ? 255 : 0;
  } else if (col_type == 6) {
    unsigned v = p[0] | ((unsigned)p[1] << 8);
    out[0] = (uint8_t)((v & 15u) * 17u);
    out[1] = (uint8_t)(((v >> 4) & 15u) * 17u);
    out[2] = (uint8_t)(((v >> 8) & 15u) * 17u);
    out[3] = (uint8_t)(((v >> 12) & 15u) * 17u);
  } else {
    out[0] = out[1] = out[2] = out[3] = 255;
  }
}
static unsigned ensure_white_tex(Scene *s) {
  for (unsigned i = 0; i < s->nt; i++) {
    Texture *t = &s->tex[i];
    if (t->w == 8 && t->h == 8 && t->pw == 8 && t->ph == 8 && t->pixels &&
        t->pixels[0] == 0xffffffffu && t->pixels[63] == 0xffffffffu)
      return i;
  }
  if (s->nt >= MAX_TEX)
    return UINT32_MAX;
  uint32_t *pix = alloc_tex(8u * 8u * 4u);
  if (!pix)
    return UINT32_MAX;
  for (unsigned i = 0; i < 64u; i++)
    pix[i] = 0xffffffffu;
#ifdef __3DS__
  GSPGPU_FlushDataCache(pix, 8u * 8u * 4u);
#endif
  unsigned idx = s->nt++;
  s->tex[idx] = (Texture){8, 8, 8, 8, pix};
  return idx;
}
static bool mesh(File *f, Obj o, State *st) {
  Scene *s = f->scene;
  if (s->nm >= MAX_MESH)
    return true;
  unsigned mesh_tex = st->tex;
  if (mesh_tex >= s->nt) {
    mesh_tex = ensure_white_tex(s);
    if (mesh_tex >= s->nt)
      return true;
  }
  Obj streams = ref(f, ref(f, o, 1), 1), data[15] = {0};
  if (field(streams, 0) > 14)
    return false;
  for (unsigned j = 0; j < field(streams, 0); j++) {
    Obj a = obj(f, item(f, streams, j));
    unsigned k = field(a, 2);
    if (k > 14)
      return false;
    data[k] = ref(f, ref(f, a, 1), 2);
  }
  Obj pack = data[14], lens = ref(f, ref(f, o, 3), 0);
  unsigned n = 0, step = 0, weights = 0;
  unsigned tc = 0, col_type = 0, nrm = 0, pos = 0, wt = 0;
  unsigned wt_sz = 0, uv_off = 0, col_off = 0, pos_off = 0, max_al = 1;
  if (pack.len) {
    if (pack.len < 48)
      return false;
    unsigned type = field(pack, 1);
    n = field(pack, 0);
    tc = type & 3u;
    col_type = (type >> 2) & 7u;
    nrm = (type >> 5) & 3u;
    pos = (type >> 7) & 3u;
    wt = (type >> 9) & 3u;
    weights = wt ? (1u + ((type >> 14) & 7u)) : 0u;
    if (!pos || weights > 8)
      return true;
    static const unsigned csz[4] = {0, 1, 2, 4};
    wt_sz = csz[wt];
    unsigned off = 0;
    if (weights) {
      off += wt_sz * weights;
      if (wt_sz > max_al)
        max_al = wt_sz;
    }
    if (tc) {
      unsigned a = csz[tc];
      off = align_up(off, a);
      uv_off = off;
      off += 2 * a;
      if (a > max_al)
        max_al = a;
    }
    if (col_type >= 4 && col_type <= 7) {
      unsigned a = (col_type == 7) ? 4u : 2u;
      off = align_up(off, a);
      col_off = off;
      off += a;
      if (a > max_al)
        max_al = a;
    }
    if (nrm) {
      unsigned a = csz[nrm];
      off = align_up(off, a);
      off += 3 * a;
      if (a > max_al)
        max_al = a;
    }
    {
      unsigned a = csz[pos];
      off = align_up(off, a);
      pos_off = off;
      off += 3 * a;
      if (a > max_al)
        max_al = a;
    }
    step = align_up(off, max_al);
    if (!step || n > (pack.len - 48) / step || weights > st->weights)
      return true;
  } else {
    n = data[1].len / 12;
    if ((data[4].len && data[4].len / 8 < n) || (data[2].len && data[2].len / 4 < n))
      return true;
  }
  if (!n || n > MAX_VERT - s->nv)
    return true;
  /* Compute index count first to guard s->idx capacity */
  unsigned prim = field(o, 4);
  unsigned add_idx = 0;
  if (prim == 3 && n % 3 == 0) {
    add_idx = n;
  } else if (prim == 4) {
    unsigned cursor = 0;
    for (unsigned i = 0; i < lens.len / 4; i++) {
      unsigned l = field(lens, i);
      if (l > n - cursor || l < 3)
        return true;
      add_idx += (l - 2) * 3;
      cursor += l;
    }
    if (cursor != n)
      return true;
  } else {
    return true;
  }
  if (s->ni + add_idx > MAX_VERT * 3)
    return true;
  unsigned first = s->nv;
  for (unsigned j = 0; j < n; j++) {
    Vertex *v = s->v + s->nv;
    Influence *inf = s->skin + s->nv++;
    memset(inf, 0, sizeof *inf);
    if (pack.len) {
      Bytes p = pack.p + 48 + j * step;
      for (unsigned k = 0; k < weights; k++) {
        inf->joint[k] = (uint8_t)st->map[k];
        if (wt == 1)
          inf->weight[k] = (uint16_t)(p[k] * 257u);
        else if (wt == 2)
          inf->weight[k] = (uint16_t)(p[k * 2] | (p[k * 2 + 1] << 8));
        else {
          float fw = real(p + k * 4);
          if (!(fw >= 0.0f))
            fw = 0.0f;
          else if (fw > 1.0f)
            fw = 1.0f;
          inf->weight[k] = (uint16_t)(fw * 32767.0f);
        }
      }
      if (tc == 3) {
        v->uv[0] = real(p + uv_off);
        v->uv[1] = 1.0f - real(p + uv_off + 4);
      } else if (tc == 2) {
        v->uv[0] = read_i16(p + uv_off) / 32768.0f;
        v->uv[1] = 1.0f - read_i16(p + uv_off + 2) / 32768.0f;
      } else if (tc == 1) {
        v->uv[0] = (int8_t)p[uv_off] / 128.0f;
        v->uv[1] = 1.0f - (int8_t)p[uv_off + 1] / 128.0f;
      } else {
        v->uv[0] = 0.0f;
        v->uv[1] = 0.0f;
      }
      decode_color(v->color, p + col_off, col_type);
      if (pos == 3) {
        memcpy(v->xyz, p + pos_off, 12);
      } else if (pos == 2) {
        v->xyz[0] = read_i16(p + pos_off) / 32768.0f;
        v->xyz[1] = read_i16(p + pos_off + 2) / 32768.0f;
        v->xyz[2] = read_i16(p + pos_off + 4) / 32768.0f;
      } else {
        v->xyz[0] = (int8_t)p[pos_off] / 128.0f;
        v->xyz[1] = (int8_t)p[pos_off + 1] / 128.0f;
        v->xyz[2] = (int8_t)p[pos_off + 2] / 128.0f;
      }
    } else {
      memcpy(v->xyz,data[1].p+12*j,12);
      if(data[2].len)memcpy(v->color,data[2].p+4*j,4);
      else memset(v->color,255,4);
      v->uv[0]=v->uv[1]=0;
      if(data[4].len){
        Bytes uv=data[4].p+8*j;
        v->uv[0]=real(uv);v->uv[1]=1.f-real(uv+4);
      }
    }
    transform(v->xyz, st->m, false);
    if (!weights && st->joint < s->nb) {
      if (!st->world_joint)
        transform(v->xyz, s->bones[st->joint].inv, true);
      inf->joint[0] = (uint8_t)st->joint;
      inf->weight[0] = 32767;
    }
    if (!pack.len && data[5].len && st->weights) {
      inf->weight[0] = 32767;
      inf->joint[0] = (uint8_t)st->map[0];
    }
    for (int t = 0; t < 3; t++)
      if (!isfinite(v->xyz[t])) {
        s->nv = first;
        return true;
      }
  }
  Mesh *m = &s->mesh[s->nm++];
  m->texture = mesh_tex;
  m->field_id = st->field_id;
  m->blend = st->blend;
  m->offset = s->ni;
  if (prim == 3) {
    for (unsigned i = 0; i < n; i++)
      s->idx[s->ni++] = (uint16_t)(first + i);
  } else {
    unsigned cursor = 0;
    for (unsigned i = 0; i < lens.len / 4; i++) {
      unsigned l = field(lens, i);
      for (unsigned k = 2; k < l; k++) {
        s->idx[s->ni++] = (uint16_t)(first + cursor + k - 2 + (k & 1));
        s->idx[s->ni++] = (uint16_t)(first + cursor + k - 1 - (k & 1));
        s->idx[s->ni++] = (uint16_t)(first + cursor + k);
      }
      cursor += l;
    }
  }
  m->count = s->ni - m->offset;
  return true;
}
// Morph positions are packed XYZ triples in a padded stream. Resolve the
// expanded triangle vertices once at load time, before discarding the IGB.
static Obj morph_xyz(File *f, Obj array) {
  Obj list = ref(f, array, 1);
  Obj stream = obj(f, item(f, list, 0));
  return ref(f, ref(f, stream, 1), 2);
}
static void morph_read(File *f, Obj list, Obj geom, unsigned first, State *st,
                       int slot_id) {
  Scene *s = f->scene;
  unsigned actor = s->second.first != 0;
  unsigned nt = field(list, 0);
  unsigned n = s->nv - first, points = field(list, 4);
  static const unsigned kMaxMorph[MORPH_SLOTS] = {17u, 6u, 4u, 4u};
  if (slot_id < 0 || slot_id >= MORPH_SLOTS || !nt ||
      nt > kMaxMorph[slot_id] || !n || n > 4096u || !points ||
      points > 4096u || s->morph[actor][slot_id].delta)
    return;
  Obj base = morph_xyz(f, ref(f, list, 3)), src = morph_xyz(f, ref(f, geom, 1));
  if (base.len < 12 * points || src.len < 12 * n)
    return;
  Obj shapes[17];
  for (unsigned k = 0; k < nt; k++) {
    shapes[k] = morph_xyz(f, obj(f, item(f, list, k)));
    if (shapes[k].len < 12 * points)
      return;
  }
  /* Build map from expanded vertex index -> base point index once */
  uint16_t *map = malloc(n * sizeof *map);
  if (!map)
    return;
  for (unsigned i = 0; i < n; i++) {
    unsigned j = 0;
    while (j < points && memcmp(base.p + j * 12, src.p + i * 12, 12))
      j++;
    map[i] = j < points ? (uint16_t)j : 0xffffu;
  }
  MorphSlot *ms = &s->morph[actor][slot_id];
  int16_t *d = calloc((size_t)nt * n * 3u, sizeof *d);
  float *tmp = calloc((size_t)n * 3u, sizeof *tmp);
  if (!d || !tmp) {
    free(map);
    free(d);
    free(tmp);
    return;
  }
  for (unsigned k = 0; k < nt; k++) {
    shapes[k] = morph_xyz(f, obj(f, item(f, list, k)));
    float mx = 0.f;
    for (unsigned i = 0; i < n; i++) {
      uint16_t j = map[i];
      if (j == 0xffffu) {
        tmp[i * 3 + 0] = tmp[i * 3 + 1] = tmp[i * 3 + 2] = 0.f;
        continue;
      }
      float v[3], rv[3] = {0.f, 0.f, 0.f};
      memcpy(v, shapes[k].p + (size_t)j * 12, 12);
      for (int r = 0; r < 3; r++)
        for (int l = 0; l < 3; l++)
          rv[r] += st->m[l * 4 + r] * v[l];
      if (!st->weights && st->joint < s->nb && !st->world_joint) {
        float tv[3] = {0.f, 0.f, 0.f};
        const float *im = s->bones[st->joint].inv;
        for (int r = 0; r < 3; r++)
          tv[r] =
              rv[0] * im[4 * r] + rv[1] * im[4 * r + 1] + rv[2] * im[4 * r + 2];
        rv[0] = tv[0];
        rv[1] = tv[1];
        rv[2] = tv[2];
      }
      for (int r = 0; r < 3; r++) {
        tmp[i * 3 + r] = rv[r];
        float av = fabsf(rv[r]);
        if (av > mx)
          mx = av;
      }
    }
    ms->scale[k] = mx > 0.f ? (mx / 32767.f) : 0.f;
    float inv_s = mx > 0.f ? (32767.f / mx) : 0.f;
    int16_t *dst = d + (size_t)k * n * 3u;
    for (unsigned i = 0; i < n * 3u; i++) {
      int q = (int)lrintf(tmp[i] * inv_s);
      if (q > 32767)
        q = 32767;
      if (q < -32767)
        q = -32767;
      dst[i] = (int16_t)q;
    }
  }
  free(tmp);
  free(map);
  ms->first = first;
  ms->count = n;
  ms->targets = nt;
  ms->delta = d;
  if (slot_id == MORPH_FACE && nt == 17u && !s->face[actor].count) {
    s->face[actor].first = first;
    s->face[actor].count = n;
  }
}
void morph_apply(const Scene *s, Vertex *dst, unsigned actor, unsigned slot,
                 const float *weights) {
  if (actor >= 2u || slot >= MORPH_SLOTS)
    return;
  const MorphSlot *ms = &s->morph[actor][slot];
  if (!ms->delta || !ms->count)
    return;
  unsigned n = ms->count, first = ms->first, nt = ms->targets;
  const int16_t *track[17];
  float gain[17];
  unsigned active = 0;
  for (unsigned k = 0; k < nt && k < 17; k++) {
    if (fabsf(weights[k]) < 1e-4f || ms->scale[k] == 0.f)
      continue;
    track[active] = ms->delta + (size_t)k * n * 3;
    gain[active++] = weights[k] * ms->scale[k];
  }
  for (unsigned i = 0; i < n; i++) {
    float x = s->v[first + i].xyz[0], y = s->v[first + i].xyz[1],
          z = s->v[first + i].xyz[2];
    for (unsigned k = 0; k < active; k++) {
      float ws = gain[k];
      const int16_t *p = track[k] + i * 3;
      x += ws * (float)p[0];
      y += ws * (float)p[1];
      z += ws * (float)p[2];
    }
    dst[first + i].xyz[0] = x;
    dst[first + i].xyz[1] = y;
    dst[first + i].xyz[2] = z;
  }
}
void face_pose(const Scene *s, Vertex *dst, unsigned actor,
               const FacePose pose[2]) {
  float w[17] = {0};
  w[16] = (pose[0].prev == 1 ? 1.f - pose[0].mix : 0.f) +
          (pose[0].id == 1 ? pose[0].mix : 0.f);
  if (pose[1].prev < 8)
    w[8 + pose[1].prev] += 1.f - pose[1].mix;
  if (pose[1].id < 8)
    w[8 + pose[1].id] += pose[1].mix;
  morph_apply(s, dst, actor, MORPH_FACE, w);
}
enum { MAX_TITLE_TRACKS = 128 };
typedef struct {
  float t, pos[3], rot[4], scale[3];
} TitleKey;
typedef struct TitleTrack {
  unsigned first, end, n;
  uint8_t mode;
  bool is_local;
  float base[16];
  TitleKey *key;
} TitleTrack;
typedef struct {
  float t, u, v;
} UvKey;
typedef struct UvTrack {
  unsigned first, end, n;
  UvKey *key;
} UvTrack;
static bool mat_has_zero_row(const float m[16]) {
  for (int k = 0; k < 3; k++) {
    float norm = m[4 * k + 0] * m[4 * k + 0] + m[4 * k + 1] * m[4 * k + 1] +
                 m[4 * k + 2] * m[4 * k + 2];
    if (norm < 1e-12f)
      return true;
  }
  return false;
}
static float seconds(Obj ticks, unsigned k);
static void title_read(File *f, Obj o, unsigned first) {
  Scene *s = f->scene;
  Obj seq = ref(f, o, 21);
  if (!is(seq, "igTransformSequence1_5") || first >= s->nv)
    return;
  unsigned f20 = field(o, 20);
  unsigned mode = field(seq, 15);
  Obj tl = ref(f, seq, 11), ticks = ref(f, tl, 2);
  Obj pos = ref(f, ref(f, seq, 0), 2), rot = ref(f, ref(f, seq, 1), 2),
      sc = ref(f, ref(f, seq, 2), 2);
  unsigned n = field(tl, 0);
  if (!n || n > 512 || ticks.len < n * 8)
    return;
  bool has_pos = (mode & 1u) != 0 && pos.len >= n * 12;
  if (f20 == 9u) {
    if (!has_pos || s->uv_count >= MAX_TITLE_TRACKS)
      return;
    if (!s->uv_tracks)
      s->uv_tracks = calloc(MAX_TITLE_TRACKS, sizeof *s->uv_tracks);
    if (!s->uv_tracks)
      return;
    UvTrack *uv = s->uv_tracks + s->uv_count;
    uv->key = calloc(n, sizeof *uv->key);
    if (!uv->key)
      return;
    uv->first = first;
    uv->end = s->nv;
    uv->n = n;
    for (unsigned i = 0; i < n; i++) {
      uv->key[i].t = seconds(ticks, i);
      uv->key[i].u = real(pos.p + 12 * i);
      uv->key[i].v = real(pos.p + 12 * i + 4);
    }
    s->uv_count++;
    return;
  }
  if (s->title_count >= MAX_TITLE_TRACKS)
    return;
  bool has_quat = (mode & 2u) != 0 && rot.len >= n * 16;
  bool has_euler = (mode & 4u) != 0 && rot.len >= n * 16;
  bool has_scale = (mode & 8u) != 0 && sc.len >= n * 12;
  if (!has_pos && !has_quat && !has_euler && !has_scale)
    return;
  if (!s->title)
    s->title = calloc(MAX_TITLE_TRACKS, sizeof *s->title);
  if (!s->title)
    return;
  TitleTrack *tr = s->title + s->title_count;
  tr->key = calloc(n, sizeof *tr->key);
  if (!tr->key)
    return;
  tr->first = first;
  tr->end = s->nv;
  tr->n = n;
  tr->mode = (uint8_t)mode;
  memcpy(tr->base, o.p + 16, 64);
  tr->is_local = mat_has_zero_row(tr->base);
  for (unsigned i = 0; i < n; i++) {
    TitleKey *k = tr->key + i;
    k->t = seconds(ticks, i);
    if (has_pos) {
      memcpy(k->pos, pos.p + 12 * i, 12);
    } else {
      k->pos[0] = tr->base[12];
      k->pos[1] = tr->base[13];
      k->pos[2] = tr->base[14];
    }
    if (has_quat || has_euler) {
      memcpy(k->rot, rot.p + 16 * i, 16);
    } else {
      k->rot[0] = k->rot[1] = k->rot[2] = 0.f;
      k->rot[3] = 1.f;
    }
    for (int j = 0; j < 3; j++)
      k->scale[j] = has_scale ? real(sc.p + 12 * i + 4 * j) : 1.f;
  }
  s->title_count++;
}
void title_pose(const Scene *s, Vertex *dst, float time) {
  for (unsigned i = 0; i < s->title_count; i++) {
    const TitleTrack *tr = s->title + i;
    float duration = tr->key[tr->n - 1].t;
    float t = duration > 0 ? fmodf(time, duration) : 0;
    unsigned j = 0;
    while (j + 1 < tr->n && tr->key[j + 1].t <= t)
      j++;
    const TitleKey *a = tr->key + j, *b = j + 1 < tr->n ? a + 1 : a;
    float u = b->t > a->t ? fmaxf(0, (t - a->t) / (b->t - a->t)) : 0;
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (tr->mode & 4u) {
      /* Euler degrees (rx, ry, rz) */
      float rad = 0.01745329252f;
      float rx =
          rad * (a->rot[0] + u * remainderf(b->rot[0] - a->rot[0], 360.f));
      float ry =
          rad * (a->rot[1] + u * remainderf(b->rot[1] - a->rot[1], 360.f));
      float rz =
          rad * (a->rot[2] + u * remainderf(b->rot[2] - a->rot[2], 360.f));
      float cx = cosf(rx), sx = sinf(rx), cy = cosf(ry), sy = sinf(ry),
            cz = cosf(rz), sz = sinf(rz);
      m[0] = cz * cy;
      m[1] = sz * cy;
      m[2] = -sy;
      m[4] = cz * sy * sx - sz * cx;
      m[5] = sz * sy * sx + cz * cx;
      m[6] = cy * sx;
      m[8] = cz * sy * cx + sz * sx;
      m[9] = sz * sy * cx - cz * sx;
      m[10] = cy * cx;
    } else if (tr->mode & 2u) {
      float dot = 0, q[4];
      for (int k = 0; k < 4; k++)
        dot += a->rot[k] * b->rot[k];
      for (int k = 0; k < 4; k++)
        q[k] = (1 - u) * a->rot[k] + (dot < 0 ? -u : u) * b->rot[k];
      float x = q[0], y = q[1], z = q[2], w = q[3],
            h = 2 / fmaxf(1e-6f, x * x + y * y + z * z + w * w);
      m[0] = 1 - h * (y * y + z * z);
      m[1] = h * (x * y - z * w);
      m[2] = h * (x * z + y * w);
      m[4] = h * (x * y + z * w);
      m[5] = 1 - h * (x * x + z * z);
      m[6] = h * (y * z - x * w);
      m[8] = h * (x * z - y * w);
      m[9] = h * (y * z + x * w);
      m[10] = 1 - h * (x * x + y * y);
    }
    float inv[3];
    for (int k = 0; k < 3; k++) {
      m[12 + k] = (1 - u) * a->pos[k] + u * b->pos[k];
      float sc_v = (1 - u) * a->scale[k] + u * b->scale[k];
      if (tr->is_local) {
        inv[k] = sc_v;
      } else {
        float norm = 0;
        for (int r = 0; r < 3; r++)
          norm += tr->base[4 * k + r] * tr->base[4 * k + r];
        inv[k] = sc_v / fmaxf(1e-6f, norm);
      }
    }
    for (unsigned v = tr->first; v < tr->end; v++) {
      float *p = dst[v].xyz;
      memcpy(p, s->v[v].xyz, 12);
      if (!tr->is_local)
        transform(p, tr->base, true);
      for (int k = 0; k < 3; k++)
        p[k] *= inv[k];
      transform(p, m, false);
    }
  }
  for (unsigned i = 0; i < s->uv_count; i++) {
    const UvTrack *uv = s->uv_tracks + i;
    float duration = uv->key[uv->n - 1].t;
    float t = duration > 0 ? fmodf(time, duration) : 0;
    unsigned j = 0;
    while (j + 1 < uv->n && uv->key[j + 1].t <= t)
      j++;
    const UvKey *a = uv->key + j, *b = j + 1 < uv->n ? a + 1 : a;
    float u = b->t > a->t ? fmaxf(0, (t - a->t) / (b->t - a->t)) : 0;
    float du = (1 - u) * a->u + u * b->u;
    float dv = (1 - u) * a->v + u * b->v;
    for (unsigned v = uv->first; v < uv->end; v++) {
      dst[v].uv[0] = s->v[v].uv[0] + du;
      dst[v].uv[1] = s->v[v].uv[1] - dv;
    }
  }
}
static bool walk(File *f, unsigned id, State st, unsigned depth) {
  Obj o = obj(f, id);
  Scene *s = f->scene;
  if (!o.p || depth > 48 || ++f->visited > 32768)
    return false;
  if (is(o, "igCamera"))
    return true;
  if (is(o, "igTransform")) {
    if (o.len < 80)
      return false;
    float m[16];
    memcpy(m, o.p + 16, 64);
    bool skip_singular = s->read_title && o.len >= 88 && field(o, 20) == 0u &&
                         field(o, 21) < f->count && mat_has_zero_row(m);
    if (!skip_singular) {
      float temp[16] = {0};
      for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
          for (int k = 0; k < 4; k++)
            temp[i * 4 + j] += m[i * 4 + k] * st.m[k * 4 + j];
      memcpy(st.m, temp, 64);
    }
  }
  if (is(o, "igModelViewMatrixBoneSelect")) {
    unsigned j = field(o, 4);
    bool remapped = false;
    if (j > s->nb - f->base && field(o, 0) < f->nn) {
      const char *n = f->names[field(o, 0)];
      if (!strcmp(n, "Reye") || !strcmp(n, "Leye")) {
        for (unsigned k = f->base; k < s->nb; k++)
          if (s->bones[k].name[0] == n[0] &&
              !strcmp(s->bones[k].name + 1, "_eye_ctrl")) {
            j = k - f->base + 1;
            remapped = true;
          }
      }
    }
    if (!j || j > s->nb - f->base)
      j = 1;
    st.joint = f->base + j - 1;
    st.world_joint = remapped;
  }
  if (is(o, "igBlendMatrixSelect")) {
    Obj map = ref(f, o, 6);
    st.weights = field(map, 0);
    if (st.weights > 8)
      return false;
    for (unsigned k = 0; k < st.weights; k++) {
      unsigned j = item(f, map, k);
      if (j >= s->nb - f->base)
        return false;
      st.map[k] = f->base + j;
    }
  }
  if (is(o, "igGeometry") || is(o, "igAttrSet") ||
      is(o, "igBlendMatrixSelect") || is(o, "igMorphInstance2")) {
    Obj list = ref(f, o, 4);
    if (field(list, 0) > 64)
      return false;
    for (unsigned i = 0; i < field(list, 0); i++) {
      Obj a = obj(f, item(f, list, i));
      if (is(a, "igBlendFunctionAttr")) {
        unsigned src = field(a, 1), dst = field(a, 2), eq = field(a, 3);
        if (eq == 2)
          st.blend = 4;
        else
          st.blend = dst == 5 ? 1 : dst == 1 ? (src == 1 ? 3 : 2) : 0;
      }
      if (is(a, "igTextureBindAttr")) {
        unsigned j = field(ref(f, a, 1), 8);
        if (j < f->count && f->material[j] >= 0)
          st.tex = (unsigned)f->material[j];
      }
      Obj morph = {0};
      unsigned first = s->nv;
      if (is(a, "igMorphedGeometryAttr2"))
        morph = ref(f, a, 2);
      if (is(a, "igMorphedGeometryAttr2"))
        a = ref(f, a, 1);
      if (is(a, "igGeometryAttr2") && !mesh(f, a, &st))
        return false;
      if (morph.p && s->nb) {
        int slot_id = -1;
        if (is(o, "igMorphInstance2") && field(o, 0) < f->nn) {
          const char *mn = f->names[field(o, 0)];
          if (strstr(mn, "faceShape"))
            slot_id = MORPH_FACE;
          else if (strstr(mn, "mayuShape"))
            slot_id = MORPH_MAYU;
          else if (strstr(mn, "LeyeShape"))
            slot_id = MORPH_LEYE;
          else if (strstr(mn, "ReyeShape"))
            slot_id = MORPH_REYE;
        }
        if (slot_id < 0 && field(morph, 0) == 17u)
          slot_id = MORPH_FACE;
        if (slot_id >= 0)
          morph_read(f, morph, a, first, &st, slot_id);
      }
    }
  }
  unsigned first_title = s->nv;
  Obj kids = ref(f, o, 3);
  if (!is(kids, "igNodeList") || field(kids, 0) > 4096)
    return true;
  // Multi-field PV archives use one child per DSC field under Scene Root.
  bool fields = !depth && is(o, "igGroup") && field(o, 0) < f->nn &&
                !strcmp(f->names[field(o, 0)], "Scene Root");
  for (unsigned i = 0; i < field(kids, 0); i++) {
    if (fields)
      st.field_id = i + 1;
    if (!walk(f, item(f, kids, i), st, depth + 1))
      return false;
  }
  if (s->read_title && is(o, "igTransform") && o.len >= 88)
    title_read(f, o, first_title);
  return true;
}
bool igb_append(Scene *s, Bytes b, size_t n) {
  File *f = calloc(1, sizeof *f);
  if (!f)
    return false;
  f->scene = s;
  bool ok = parse(f, b, n) && f->root >= 0;
  for (unsigned i = 0; ok && i < f->count; i++) {
    Obj o = f->obj[i];
    if (is(o, "igImage"))
      ok = image(f, i);
    if (is(o, "igSkeleton"))
      ok = skeleton(f, o);
  }
  State st = {.m = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1},
              .tex = UINT32_MAX,
              .joint = UINT32_MAX};
  if (ok) {
    unsigned before=s->nm;
    ok = walk(f, (unsigned)f->root, st, 0);
    // Some title actors expose only an igActor through igSceneInfo. Their
    // actual renderable subtree lives under the separate igSkin root.
    if(ok && before==s->nm && s->nb){
      for(unsigned k=0;k<f->count;k++)if(is(f->obj[k],"igSkin")){
        unsigned skin_root=field(f->obj[k],1);
        if(skin_root!=(unsigned)f->root)ok=walk(f,skin_root,st,0);
        break;
      }
    }
  }
  free(f->obj);
  free(f->names);
  free(f->material);
  free(f);
  return ok;
}
static bool append(Scene *s, Cpk *c, const char *name) {
  const CpkEntry *e = cpk_find(c, name);
  if (!e || e->size > 8 * 1024 * 1024)
    return false;
  uint8_t *b = malloc(e->size);
  bool ok =
      b && cpk_extract(c, e, b, e->size, NULL, 0) && igb_append(s, b, e->size);
  free(b);
  return ok;
}
void scene_free(Scene *s) {
  for (unsigned i = 0; i < s->title_count; i++)
    free(s->title[i].key);
  free(s->title);
  for (unsigned i = 0; i < s->uv_count; i++)
    free(s->uv_tracks[i].key);
  free(s->uv_tracks);
  free(s->face[0].delta);
  free(s->face[1].delta);
  for (int a = 0; a < 2; a++)
    for (int sl = 0; sl < MORPH_SLOTS; sl++)
      free(s->morph[a][sl].delta);
  for (unsigned i = 0; i < s->nt; i++)
    tex_free(s->tex + i);
  memset(s, 0, sizeof *s);
}
static void rollback_scene(Scene *s, unsigned nv0, unsigned ni0, unsigned nm0,
                           unsigned nb0, unsigned nt0) {
  while (s->nt > nt0)
    tex_free(&s->tex[--s->nt]);
  for (unsigned i = 0; i < 2; i++) {
    if (s->face[i].first >= nv0) {
      free(s->face[i].delta);
      memset(&s->face[i], 0, sizeof s->face[i]);
    }
    for (int sl = 0; sl < MORPH_SLOTS; sl++)
      if (s->morph[i][sl].first >= nv0) {
        free(s->morph[i][sl].delta);
        memset(&s->morph[i][sl], 0, sizeof s->morph[i][sl]);
      }
  }
  if (s->nb > nb0)
    memset(s->bones + nb0, 0, (s->nb - nb0) * sizeof *s->bones);
  if (s->body_meshes > nm0)
    s->body_meshes = 0;
  if (s->body_bones > nb0)
    s->body_bones = 0;
  s->nv = nv0;
  s->ni = ni0;
  s->nm = nm0;
  s->nb = nb0;
}
static void pack_skin_range(Scene *s, unsigned from, unsigned to,
                            unsigned bone_base, unsigned bone_count,
                            uint8_t map_out[26], uint8_t *map_n_out) {
  int inv[MAX_BONE];
  memset(inv, -1, sizeof inv);
  unsigned used = 0;
  for (unsigned i = from; i < to; i++) {
    Vertex *v = &s->v[i];
    const Influence *inf = &s->skin[i];
    unsigned top_j[4] = {0}, top_w[4] = {0};
    for (int k = 0; k < 8; k++) {
      unsigned w = inf->weight[k];
      if (!w)
        continue;
      int slot = -1;
      for (int t = 0; t < 4; t++) {
        if (w > top_w[t]) {
          slot = t;
          break;
        }
      }
      if (slot >= 0) {
        for (int t = 3; t > slot; t--) {
          top_w[t] = top_w[t - 1];
          top_j[t] = top_j[t - 1];
        }
        top_w[slot] = w;
        top_j[slot] = inf->joint[k];
      }
    }
    unsigned sum = top_w[0] + top_w[1] + top_w[2] + top_w[3];
    if (!sum) {
      v->joints[0] = v->joints[1] = v->joints[2] = v->joints[3] = 0;
      v->weights[0] = 255;
      v->weights[1] = v->weights[2] = v->weights[3] = 0;
      continue;
    }
    unsigned out_sum = 0;
    for (int t = 0; t < 4; t++) {
      unsigned g = top_j[t];
      unsigned local =
          (g >= bone_base && g < bone_base + bone_count) ? (g - bone_base) : 0u;
      unsigned slot = 0u;
      if (top_w[t]) {
        if (inv[local] < 0) {
          if (used < 26u) {
            map_out[used] = (uint8_t)local;
            inv[local] = (int)used++;
          } else {
            inv[local] = 25;
          }
        }
        slot = (unsigned)inv[local];
      }
      v->joints[t] = (uint8_t)(slot * 3u);
      unsigned nw = (top_w[t] * 255u + sum / 2u) / sum;
      if (nw > 255u)
        nw = 255u;
      v->weights[t] = (uint8_t)nw;
      out_sum += nw;
    }
    if (out_sum != 255u) {
      int diff = 255 - (int)out_sum;
      int nw0 = (int)v->weights[0] + diff;
      if (nw0 < 0)
        nw0 = 0;
      if (nw0 > 255)
        nw0 = 255;
      v->weights[0] = (uint8_t)nw0;
    }
  }
  *map_n_out = (uint8_t)used;
}
// Default pairings for duet PVs. Explicit player module overrides role zero.
typedef struct {
  int pv;
  const char *main, *sub;
} Pair;
static const Pair pairs[] = {
    {40, "skin00_000", "skin01_000"}, {70, "skin02_000", "skin01_000"},
    {77, "skin03_000", "skin05_001"}, {81, "skin00_000", "skin01_000"},
    {83, "skin02_000", "skin01_000"}, {84, "skin01_000", "skin02_000"},
    {93, "skin05_001", "skin04_000"}, {96, "skin01_000", "skin02_000"}};
static void add_partner(Scene *s, Cpk *c, const char *name) {
  Rig *r = &s->second;
  Joint saved[MAX_BONE];
  memcpy(saved, s->bones, sizeof saved);
  unsigned nb = s->nb, nv = s->nv, ni = s->ni, nt = s->nt;
  r->first = s->nm;
  s->nb = 0;
  memset(s->bones, 0, sizeof s->bones);
  char path[40];
  bool embedded=!strncmp(name,"TIT_",4);
  snprintf(path, sizeof path,embedded?"%s.igb":"%sb.igb",name);
  bool ok = append(s, c, path) && s->nv > nv && s->nb;
  unsigned split = s->nv;
  r->split = s->nm;
  r->body_bones = s->nb;
  snprintf(path, sizeof path, "%sh.igb", name);
  if (ok && (embedded || (append(s,c,path)&&s->nv>split && s->nb>r->body_bones))) {
    r->end = s->nm;
    r->nb = s->nb;
    memcpy(r->bones, s->bones, sizeof saved);
    pack_skin_range(s, nv, split, 0, r->body_bones, r->bone_map[0],
                    &r->bone_map_n[0]);
    pack_skin_range(s, split, s->nv, r->body_bones, r->nb - r->body_bones,
                    r->bone_map[1], &r->bone_map_n[1]);
  } else {
    rollback_scene(s, nv, ni, r->first, nb, nt);
    memset(r, 0, sizeof *r);
  }
  memcpy(s->bones, saved, sizeof saved);
  s->nb = nb;
}
bool scene_load_pv_mod(Scene *s, const char *root, int pv, const char *mod) {
  memset(s, 0, sizeof *s);
  Cpk c = {0};
  bool stage_ok = false;
  if (is_room_scene(pv)) {
    static const char *const rooms[] = {
      "voc_t01_mik_rom01M.igb",
      "voc_t02_rin_rom01M.igb",
      "voc_t03_len_rom01M.igb",
      "voc_t04_luk_rom01M.igb",
      "voc_t05_kai_rom01M.igb",
      "voc_t06_mei_rom01M.igb",
      "voc_t07_nru_rom01M.igb",
      "voc_t08_hak_rom01M.igb",
      "voc_t09_sak_rom01M.igb",
      "voc_t14_pri_rom01M.igb",
      "voc_t15_cak_rom01M.igb",
      "voc_t17_sou_rom01M.igb",
      "voc_t19_kar_rom01M.igb",
      "voc_t20_cas_rom01M.igb",
      "voc_t21_cls_rom01M.igb",
      "voc_t22_che_rom01M.igb",
      "voc_t25_rom01M.igb",
      "voc_t26_rom01M.igb",
      "voc_t27_rom01M.igb",
      "voc_t28_rom01M.igb",
      "voc_t29_rom01M.igb",
      "voc_t30_rom01M.igb",
      "voc_t31_rom01M.igb",
      "voc_t32_rom01M.igb",
      "voc_t33_rom01M.igb",
      "voc_t34_rom01M.igb",
      "voc_t35_rom01M.igb",
      "voc_t36_rom01M.igb"
    };
    _Static_assert(sizeof rooms / sizeof *rooms == ROOM_SCENE_COUNT, "room table");
    if (!open_archive(&c, root, 3)) return false;
    const char *shell = rooms[ROOM_SCENE_BASE-pv];
    stage_ok = append(s, &c, shell) && s->nv && s->nm;
    /* Furniture files already store their world transforms. */
    static const char *const objects[] = {"bed01","chr01","chr02","shf01","shf02","tab01"};
    for (unsigned i=0;stage_ok && i<sizeof objects/sizeof *objects;i++) {
      char path[48];
      snprintf(path,sizeof path,"%s",shell);
      char *suffix=strrchr(path,'_');
      if (!suffix) {stage_ok=false;break;}
      memcpy(suffix+1,objects[i],5);
      unsigned before=s->nm;
      stage_ok=append(s,&c,path) && s->nm>before;
    }
    cpk_close(&c);
    if (!stage_ok) {
      scene_free(s);
      return false;
    }
  }
  if ((pv == -7 || pv == -1 || (pv <= -2 && pv >= -6) || pv == -10 || pv == -11) &&
      open_archive(&c, root, 3)) {
    s->read_title = (pv <= -1 && pv >= -7) || pv == -10;
    const char *stage_name = pv == -7 ? "ope00_00_00.igb" : pv == -10 || pv == -11 ? "field_sys.igb"
                             : pv == -6             ? "TIT_00_00_04.igb"
                             : pv == -5             ? "TIT_00_00_03.igb"
                             : pv == -4             ? "TIT_00_00_01.igb"
                             : pv == -3             ? "TIT_00_00_02.igb"
                             : pv == -2             ? "TIT_00_00_00.igb"
                                                    : NULL;
    stage_ok = (stage_name ? append(s, &c, stage_name)
                           : (append(s, &c, "HOM_00_00_00M.igb") &&
                              append(s, &c, "HOM_00_00_01M.igb") &&
                              append(s, &c, "HOM_00_00_02M.igb"))) &&
               s->nv > 0 && s->nm > 0;
    s->read_title = false;
    cpk_close(&c);
    if (!stage_ok)
      scene_free(s);
  }
  if (pv > 0 && pv < 1000 && open_archive(&c, root, 3)) {
    char field_name[32];
    snprintf(field_name, sizeof field_name, "field_pv_%d.igb", pv);
    stage_ok = append(s, &c, field_name) && s->nv > 0 && s->nm > 0;
    s->read_title = false;
    cpk_close(&c);
    if (!stage_ok)
      scene_free(s);
  }
  if (!stage_ok) {
    if (!open_archive(&c, root, 4))
      return false;
    stage_ok = append(s, &c, "fst00_00_01f.igb");
    s->read_title = false;
    cpk_close(&c);
    if (!stage_ok) {
      scene_free(s);
      return false;
    }
  }
  // Stage prop joints are baked into the static pass and never enter actor
  // palettes.
  s->nb = 0;
  memset(s->bones, 0, sizeof s->bones);
  unsigned nv0 = s->nv, ni0 = s->ni, nm0 = s->nm, nb0 = s->nb, nt0 = s->nt;
  s->stage_vertices = nv0;
  s->stage_meshes = nm0;
  if (!open_archive(&c, root, 3)) {
    scene_free(s);
    return false;
  }
  bool loaded = false;
  unsigned body_verts = nv0;
  const char *partner = NULL;
  if (pv == -2) {
    mod = "skin00_000";
  } else if (pv == -3) {
    mod = "skin04_000";
    partner = "skin05_001";
  } else if (pv == -4) {
    mod = "skin01_000";
    partner = "skin02_000";
  } else if (pv == -5) {
    if (append(s, &c, "TIT_01_00_03.igb") && s->nm>nm0 && s->nb) {
      partner="TIT_02_00_03";
      body_verts = s->nv;
      s->body_meshes = s->nm;
      s->body_bones = s->nb;
      loaded = true;
      strcpy(s->actor_module[0],"TIT_01_00_03");
    } else {
      rollback_scene(s, nv0, ni0, nm0, nb0, nt0);
    }
  } else if (pv == -6) {
    mod = "skin03_000";
    partner="TIT_02_00_04";
  }
  for (unsigned j = 0; j < sizeof pairs / sizeof pairs[0]; j++)
    if (pairs[j].pv == pv) {
      if (!mod || !*mod)
        mod = pairs[j].main;
      partner = !strncmp(mod, pairs[j].sub,6) ? pairs[j].main : pairs[j].sub;
    }
  if (!loaded && mod && mod[0]) {
    char body[32], head[32];
    snprintf(body, sizeof body, "%sb.igb", mod);
    snprintf(head, sizeof head, "%sh.igb", mod);
    if (append(s, &c, body)) {
      body_verts = s->nv;
      s->body_meshes = s->nm;
      s->body_bones = s->nb;
      loaded = append(s, &c, head);
      if(loaded)snprintf(s->actor_module[0],16,"%.10s",body);
    }
    if (!loaded)
      rollback_scene(s, nv0, ni0, nm0, nb0, nt0);
  }
  if (!loaded && pv > 0 && pv < 1000) {
    char body[32], head[32];
    snprintf(body, sizeof body, "skin00_%03db.igb", pv);
    snprintf(head, sizeof head, "skin00_%03dh.igb", pv);
    if (append(s, &c, body)) {
      body_verts = s->nv;
      s->body_meshes = s->nm;
      s->body_bones = s->nb;
      loaded = append(s, &c, head);
      if(loaded)snprintf(s->actor_module[0],16,"%.10s",body);
    }
    if (!loaded)
      rollback_scene(s, nv0, ni0, nm0, nb0, nt0);
  }
  if (!loaded) {
    if (append(s, &c, "skin00_000b.igb")) {
      body_verts = s->nv;
      s->body_meshes = s->nm;
      s->body_bones = s->nb;
      loaded = append(s, &c, "skin00_000h.igb");
      if(loaded)strcpy(s->actor_module[0],"skin00_000");
    }
  }
  unsigned main_end = s->nv;
  if (loaded && partner){
    add_partner(s,&c,partner);
    if(s->second.end)snprintf(s->actor_module[1],16,"%.15s",partner);
  }
  cpk_close(&c);
  if (!loaded) {
    scene_free(s);
    return false;
  }
  /* Pack GPU skinning joint indices (pre-multiplied by 3) & normalized weights
   */
  for (unsigned i = 0; i < s->stage_vertices; i++) {
    s->v[i].joints[0] = s->v[i].joints[1] = s->v[i].joints[2] =
        s->v[i].joints[3] = 0;
    s->v[i].weights[0] = 255;
    s->v[i].weights[1] = s->v[i].weights[2] = s->v[i].weights[3] = 0;
  }
  pack_skin_range(s, s->stage_vertices, body_verts, 0, s->body_bones,
                  s->bone_map[0], &s->bone_map_n[0]);
  pack_skin_range(s, body_verts, main_end, s->body_bones, s->nb - s->body_bones,
                  s->bone_map[1], &s->bone_map_n[1]);
  return true;
}
bool scene_load_pv(Scene *s, const char *root, int pv) {
  return scene_load_pv_mod(s, root, pv, NULL);
}
bool scene_load(Scene *s, const char *root) {
  return scene_load_pv_mod(s, root, 0, NULL);
}
bool igb_extract_tex(Cpk *c, const char *igb_name, const char *tex_substr,
                     Texture *out) {
  memset(out, 0, sizeof *out);
  const CpkEntry *e = cpk_find(c, igb_name);
  if (!e || e->size > 2 * 1024 * 1024)
    return false;
  uint8_t *buf = malloc(e->size);
  if (!buf)
    return false;
  File f = {0};
  bool ok = false;
  if (cpk_extract(c, e, buf, e->size, NULL, 0) && parse(&f, buf, e->size)) {
    Scene *tmp = calloc(1, sizeof *tmp);
    if (tmp) {
      f.scene = tmp;
      for (unsigned i = 0; i < f.count; i++) {
        Obj im = obj(&f, i);
        if (!is(im, "igImage"))
          continue;
        unsigned nv = field(im, 20);
        bool match = (nv < f.nn && strstr(f.names[nv], tex_substr) != NULL);
        if (match && image(&f, i) && tmp->nt > 0) {
          Texture *rt = &tmp->tex[tmp->nt - 1];
          /* Flip Y in-place so tex_get() matches PNG top-down orientation. */
          uint32_t *flipped = alloc_tex(4 * rt->pw * rt->ph);
          if (flipped) {
            for (unsigned y = 0; y < rt->ph; y++)
              for (unsigned x = 0; x < rt->pw; x++)
                flipped[tex_offset(rt->pw, x, rt->ph - 1 - y)] =
                    rt->pixels[tex_offset(rt->pw, x, y)];
            Texture keep = *rt;
            keep.pixels = flipped;
            tex_free(rt);
            *out = keep;
          } else {
            *out = *rt;
            *rt = (Texture){0};
          }
          ok = true;
          break;
        }
      }
      scene_free(tmp);
      free(tmp);
    }
  }
  free(f.obj);
  free(f.names);
  free(f.material);
  free(buf);
  return ok;
}
#include "motion.inc"

// HOM_00 effect_mode.igb stores three cylinder tracks, billboard transforms
// and UV animation. Preserve file order, including coincident step keys.
bool igb_entry_tracks(Cpk *c,EntryTrack tracks[ENTRY_TRACKS]) {
  memset(tracks,0,sizeof(*tracks)*ENTRY_TRACKS);
  const CpkEntry *e=cpk_find(c,"effect_mode.igb");
  if (!e || e->size>2*1024*1024) return false;
  uint8_t *buf=malloc(e->size);
  File f={0};
  unsigned count=0;
  bool ok=false;
  if (!buf || !cpk_extract(c,e,buf,e->size,NULL,0) || !parse(&f,buf,e->size))
    goto finish;
  for (unsigned i=0;i<f.count;i++) {
    Obj seq=obj(&f,i);
    if (!is(seq,"igTransformSequence1_5")) continue;
    if (count>=ENTRY_TRACKS) goto finish;
    Obj tl=ref(&f,seq,11), times=ref(&f,tl,2);
    unsigned n=field(tl,0);
    if (n<2 || n>ENTRY_KEYS || times.len<n*8) goto finish;
    EntryTrack *tr=&tracks[count++];
    tr->n=n;
    for (unsigned j=0;j<n;j++) {
      float t=seconds(times,j);
      if (!(t>=0 && t<=1.51f) || (j && t<tr->key[j-1].t)) goto finish;
      tr->key[j].t=t;
    }
    for (unsigned k=0;k<(count>74?1u:3u);k++) {
      Obj list=ref(&f,seq,k), data=ref(&f,list,2);
      unsigned stride=k==1?16:12;
      if (field(list,0)<n || data.len<n*stride) goto finish;
      for (unsigned j=0;j<n;j++) {
        EntryKey *v=&tr->key[j];
        float *out=k==0?v->pos:k==1?v->angle:v->scale;
        memcpy(out,data.p+j*stride,12);
        for (unsigned m=0;m<3;m++)
          if (!isfinite(out[m]) || fabsf(out[m])>(k==1?3600.f:32.f)) goto finish;
      }
    }
  }
  ok=count==ENTRY_TRACKS;
finish:
  if (!ok) memset(tracks,0,sizeof(*tracks)*ENTRY_TRACKS);
  free(f.names); free(f.obj); free(f.material); free(buf);
  return ok;
}
