#include "cpk.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static uint32_t le32(const uint8_t *p) {
  return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
         (uint32_t)p[3] << 24;
}
static uint64_t be(const uint8_t *p, unsigned n) {
  uint64_t v = 0;
  while (n--)
    v = (v << 8) | *p++;
  return v;
}

typedef struct {
  const char *name;
  uint32_t offset;
  unsigned type, width, storage;
} Field;

typedef struct {
  uint8_t *bytes;
  uint32_t strings, end, rows, count, stride, nfields;
  Field fields[64];
} Table;

static const char *string_at(const Table *t, uint64_t offset) {
  if (offset >= t->end - t->strings)
    return NULL;
  const char *p = (const char *)t->bytes + t->strings + offset;
  return memchr(p, 0, t->end - t->strings - offset) ? p : NULL;
}

/* Restrict the parser to bounded, plain UTF tables with a named TOC. */
static bool load(Table *t, FILE *file, uint32_t length, uint32_t off,
                 const char *tag) {
  uint8_t h[16];
  if (off > length || length - off < 16 || fseek(file, (long)off, SEEK_SET) ||
      fread(h, 1, 16, file) != 16 || memcmp(h, tag, 4) || le32(h + 12))
    return false;
  uint32_t n = le32(h + 8);
  if (n < 32 || n > length - off - 16 || n > 2 * 1024 * 1024)
    return false;
  uint8_t *p = t->bytes = malloc(n);
  if (!p || fread(p, 1, n, file) != n || memcmp(p, "@UTF", 4) ||
      be(p + 4, 4) != n - 8)
    return false;
  uint64_t r = 8 + be(p + 8, 4), s = 8 + be(p + 12, 4), e = 8 + be(p + 16, 4);
  if (r < 32 || r > s || s > e || e > n)
    return false;
  t->rows = r;
  t->strings = s;
  t->end = e;
  t->nfields = be(p + 24, 2);
  t->stride = be(p + 26, 2);
  t->count = be(p + 28, 4);
  if (t->nfields > 64 || !t->stride || t->count > (s - r) / t->stride)
    return false;
  static const unsigned widths[] = {1, 1, 2, 2, 4, 4, 8, 8, 4, 8, 4, 8};
  uint32_t pos = 32, col = 0;
  for (unsigned i = 0; i < t->nfields; i++) {
    if (pos + 5 > r)
      return false;
    Field *a = t->fields + i;
    a->type = p[pos] & 15;
    a->storage = p[pos] >> 4;
    a->name = string_at(t, be(p + pos + 1, 4));
    if (!a->name || a->type >= 12)
      return false;
    a->width = widths[a->type];
    pos += 5;
    switch (a->storage) {
    case 1:
      break;
    case 3:
      a->offset = pos;
      pos += a->width;
      break;
    case 5:
      a->offset = col;
      col += a->width;
      break;
    default:
      return false;
    }
  }
  return pos <= r && col == t->stride;
}

static uint64_t get(const Table *t, uint32_t i, const char *key, bool str) {
  for (unsigned k = 0; k < t->nfields; k++) {
    const Field *a = t->fields + k;
    if (strcmp(a->name, key))
      continue;
    if (str ? a->type != 10 : a->type > 7)
      break;
    if (a->storage == 1)
      return 0;
    uint32_t off = a->offset;
    if (a->storage == 5)
      off += t->rows + i * t->stride;
    return be(t->bytes + off, a->width);
  }
  return UINT64_MAX;
}

void cpk_close(Cpk *c) {
  if (c->file)
    fclose(c->file);
  free(c->items);
  free(c->toc);
  *c = (Cpk){0};
}

bool cpk_open(Cpk *c, const char *path) {
  Table t = {0};
  *c = (Cpk){0};
  c->file = fopen(path, "rb");
  if (!c->file || fseek(c->file, 0, SEEK_END))
    goto fail;
  long length = ftell(c->file);
  if (length < 0 || (uint64_t)length > UINT32_MAX ||
      !load(&t, c->file, length, 0, "CPK ") || t.count != 1)
    goto fail;
  uint64_t toc = get(&t, 0, "TocOffset", false);
  uint64_t start = get(&t, 0, "ContentOffset", false);
  uint64_t bytes = get(&t, 0, "ContentSize", false);
  uint64_t count = get(&t, 0, "Files", false);
  if (toc > (uint64_t)length || start > (uint64_t)length ||
      bytes > (uint64_t)length - start || count > 16384 || !count)
    goto fail;
  free(t.bytes);
  t = (Table){0};
  if (!load(&t, c->file, length, toc, "TOC ") || t.count != count)
    goto fail;
  c->items = calloc(t.count, sizeof(CpkEntry));
  if (!c->items)
    goto fail;
  c->count = t.count;
  uint64_t base = toc < start ? toc : start;
  for (uint32_t i = 0; i < t.count; i++) {
    uint64_t id = get(&t, i, "ID", false);
    uint64_t delta = get(&t, i, "FileOffset", false);
    uint64_t n = get(&t, i, "FileSize", false);
    uint64_t unpack = get(&t, i, "ExtractSize", false);
    const char *dir = string_at(&t, get(&t, i, "DirName", true));
    const char *name = string_at(&t, get(&t, i, "FileName", true));
    if (!dir || !name || !*name || id >= count || c->items[id].name ||
        delta > (uint64_t)length - base || base + delta < start ||
        base + delta > start + bytes || n > start + bytes - (base + delta) ||
        unpack > UINT32_MAX)
      goto fail;
    c->items[id] = (CpkEntry){dir, name, id, base + delta, n, unpack};
  }
  c->toc = t.bytes;
  return true;
fail:
  free(t.bytes);
  cpk_close(c);
  return false;
}

const CpkEntry *cpk_id(const Cpk *c, uint32_t id) {
  return id < c->count ? c->items + id : NULL;
}
const CpkEntry *cpk_find(const Cpk *c, const char *path) {
  for (uint32_t i = 0; i < c->count; i++) {
    const CpkEntry *a = c->items + i;
    size_t d = strlen(a->dir);
    if (d && (strncmp(a->dir, path, d) || path[d] != '/'))
      continue;
    if (!strcmp(a->name, path + d + (d != 0)))
      return a;
  }
  return NULL;
}

bool cpk_read(Cpk *c, const CpkEntry *a, size_t pos, void *dst, size_t n) {
  if (!a || cpk_id(c, a->id) != a || pos > a->stored || n > a->stored - pos)
    return false;
  if (!n)
    return true;
  return dst && !fseek(c->file, (long)(a->offset + pos), SEEK_SET) &&
         fread(dst, 1, n, c->file) == n;
}

typedef struct {
  const uint8_t *src;
  size_t next;
  unsigned byte, left;
} Bits;
static bool bits(Bits *b, unsigned n, unsigned *out) {
  unsigned v = 0;
  while (n--) {
    if (!b->left) {
      if (!b->next)
        return false;
      b->byte = b->src[--b->next];
      b->left = 8;
    }
    v = (v << 1) | ((b->byte >> --b->left) & 1);
  }
  *out = v;
  return true;
}

bool crilayla_decode(const uint8_t *src, size_t n, uint8_t *out,
                     size_t expected) {
  if (!src || !out || n < 272 || expected < 256 || memcmp(src, "CRILAYLA", 8) ||
      le32(src + 8) != expected - 256 || le32(src + 12) > n - 272)
    return false;
  Bits b = {src + 16, le32(src + 12), 0, 0};
  memcpy(out, b.src + b.next, 256);
  size_t pos = expected;
  while (pos > 256) {
    unsigned flag, v;
    if (!bits(&b, 1, &flag))
      return false;
    if (!flag) {
      if (!bits(&b, 8, &v))
        return false;
      out[--pos] = v;
      continue;
    }
    if (!bits(&b, 13, &v))
      return false;
    size_t distance = v + 3, len = 3;
    if (distance > expected - pos || len > pos - 256)
      return false;
    static const unsigned widths[] = {2, 3, 5, 8};
    for (unsigned i = 0;;) {
      unsigned width = widths[i];
      if (!bits(&b, width, &v) || v > pos - 256 - len)
        return false;
      len += v;
      if (v != (1u << width) - 1)
        break;
      if (i < 3)
        i++;
    }
    while (len--) {
      --pos;
      out[pos] = out[pos + distance];
    }
  }
  return true;
}

bool cpk_extract(Cpk *c, const CpkEntry *a, void *dst, size_t capacity,
                 void *scratch, size_t scratch_size) {
  if (!a || capacity < a->size)
    return false;
  if (a->stored == a->size)
    return cpk_read(c, a, 0, dst, a->size);
  return scratch && scratch != dst && scratch_size >= a->stored &&
         cpk_read(c, a, 0, scratch, a->stored) &&
         crilayla_decode(scratch, a->stored, dst, a->size);
}
