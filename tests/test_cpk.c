#define _POSIX_C_SOURCE 200809L
#include "cpk.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zlib.h>

static const char *names[] = {"starting", "script", "sound", "data", "umddata"};
static const uint32_t counts[] = {2, 301, 156, 2952, 200};

static void extract(Cpk *c, const char *name, uint32_t size, uint32_t crc) {
  const CpkEntry *e = cpk_find(c, name);
  assert(e && e == cpk_id(c, 0) && e->size == size);
  uint8_t *data = malloc(size);
  assert(data);
  assert(!cpk_extract(c, e, data, size - 1, NULL, 0));
  assert(cpk_extract(c, e, data, size, NULL, 0));
  assert(crc32(0, data, size) == crc);
  if (size == 47620) {
    assert(!memcmp(data, "\1\0\0\0", 4));
    assert(!memcmp(data + size - 8, "\40\0\0\0\0\0\0\0", 8));
  } else {
    assert(!memcmp(data, "AIXF", 4));
    assert(!memcmp(data + 6144, "AIXP", 4));
    assert(!memcmp(data + 6160, "\200\0\0\44\3\22\4\2", 8));
  }
  unsigned char part[4096];
  for (size_t pos = 0; pos < size; pos += sizeof part) {
    size_t n = size - pos;
    if (n > sizeof part)
      n = sizeof part;
    assert(cpk_read(c, e, pos, part, n));
    assert(!memcmp(data + pos, part, n));
  }
  printf("extract %s %u bytes CRC32 %08x PASS\n", name, size, crc);
  free(data);
}

static void archives(const char *root) {
  for (unsigned j = 0; j < 5; j++) {
    Cpk c;
    char path[1024];
    int n = snprintf(path, sizeof path, "%s/diva2ex%s.cpk", root, names[j]);
    assert(n > 0 && (size_t)n < sizeof path);
    if (!cpk_open(&c, path)) {
      fprintf(stderr, "Cannot parse %s\n", path);
      exit(1);
    }
    assert(c.count == counts[j]);
    assert(!cpk_id(&c, c.count) && !cpk_find(&c, "not_present"));
    unsigned empty = 0;
    for (uint32_t i = 0; i < c.count; i++) {
      const CpkEntry *e = cpk_id(&c, i);
      assert(e && e->id == i && e->stored == e->size);
      assert(!e->dir[0] && cpk_find(&c, e->name) == e);
      uint8_t b;
      assert(!cpk_read(&c, e, e->stored, &b, 1));
      assert(!cpk_read(&c, e, SIZE_MAX, &b, 1));
      assert(!cpk_read(&c, e, 0, &b, SIZE_MAX));
      assert(cpk_read(&c, e, e->stored, NULL, 0));
      if (!e->stored) {
        empty++;
        continue;
      }
      assert(cpk_read(&c, e, 0, &b, 1));
      assert(cpk_read(&c, e, e->stored - 1, &b, 1));
    }
    assert(empty == (j == 4 ? 35u : 0u));
    if (j == 1)
      extract(&c, "pv_37_easy.dsc", 47620, 0xcbd45137u);
    if (j == 2)
      extract(&c, "BGM_PV_37.aix", 10553344, 0x3d4b0586u);
    printf("%s: %u entries (%u empty) PASS\n", names[j], c.count, empty);
    cpk_close(&c);
    assert(!c.file && !c.items && !c.toc);
  }
}

/* Construct a backwards stream with literals C,B,A and a length-300 copy
 * at distance 3. Length consumes 2,3,5,8,8 bits including a continuation. */
static void put(uint8_t *p, int *at, unsigned v, unsigned n) {
  while (n--) {
    if ((v >> n) & 1)
      p[8 - *at / 8] |= 1u << (7 - *at % 8);
    (*at)++;
  }
}
static void layla(void) {
  uint8_t src[16 + 9 + 256] = "CRILAYLA";
  uint8_t dst[256 + 303];
  src[8] = 47;
  src[9] = 1;
  src[12] = 9;
  int at = 0;
  put(src + 16, &at, 'C', 9);
  put(src + 16, &at, 'B', 9);
  put(src + 16, &at, 'A', 9);
  put(src + 16, &at, 1, 1);
  put(src + 16, &at, 0, 13);
  put(src + 16, &at, 3, 2);
  put(src + 16, &at, 7, 3);
  put(src + 16, &at, 31, 5);
  put(src + 16, &at, 255, 8);
  put(src + 16, &at, 1, 8);
  for (int i = 0; i < 256; i++)
    src[25 + i] = (uint8_t)i;
  assert(crilayla_decode(src, sizeof src, dst, sizeof dst));
  for (int i = 0; i < 256; i++)
    assert(dst[i] == i);
  for (int i = 0; i < 303; i++)
    assert(dst[i + 256] == "ABC"[i % 3]);
  for (size_t i = 0; i < sizeof src; i++)
    assert(!crilayla_decode(src, i, dst, sizeof dst));
  assert(!crilayla_decode(src, sizeof src, dst, sizeof dst - 1));
  src[24] |= 128;
  assert(!crilayla_decode(src, sizeof src, dst, sizeof dst));
  src[24] &= 127;
  src[8]--;
  assert(!crilayla_decode(src, sizeof src, dst, sizeof dst - 1));
  src[12] = 0;
  assert(!crilayla_decode(src, sizeof src, dst, sizeof dst - 1));
  puts("CRILAYLA synthetic literal, overlapping copy, length extensions and "
       "bounds PASS");
}
/* Use only the two metadata sectors, with a sparse placeholder for content. */
static void bad_tables(const char *root) {
  char path[1024];
  snprintf(path, sizeof path, "%s/diva2exstarting.cpk", root);
  FILE *src = fopen(path, "rb");
  uint8_t metadata[4096];
  assert(src && fread(metadata, 1, sizeof metadata, src) == sizeof metadata);
  fclose(src);
  char tmp[] = "/tmp/diva-cpk-XXXXXX";
  int fd = mkstemp(tmp);
  assert(fd >= 0);
  FILE *f = fdopen(fd, "wb");
  assert(f);
  Cpk c;
  assert(!cpk_open(&c, tmp));
  assert(ftruncate(fd, 22664) == 0);
  const int offsets[] = {
      0,       8,       16,   16 + 11,   16 + 15,        16 + 19,       16 + 24,
      16 + 28, 16 + 32, 2048, 2048 + 16, 2048 + 16 + 28, 2048 + 16 + 33};
  for (size_t i = 0; i < sizeof offsets / sizeof offsets[0]; i++) {
    int pos = offsets[i];
    metadata[pos] ^= 0xff;
    rewind(f);
    assert(fwrite(metadata, 1, sizeof metadata, f) == sizeof metadata);
    assert(fflush(f) == 0);
    assert(!cpk_open(&c, tmp));
    assert(!c.file && !c.items && !c.toc);
    metadata[pos] ^= 0xff;
  }
  rewind(f);
  assert(fwrite(metadata, 1, sizeof metadata, f) == sizeof metadata);
  assert(fclose(f) == 0);
  assert(cpk_open(&c, tmp));
  cpk_close(&c);
  assert(unlink(tmp) == 0);
  puts("CPK malformed header and UTF table checks PASS");
}
int main(int argc, char **argv) {
  assert(argc == 2);
  layla();
  archives(argv[1]);
  bad_tables(argv[1]);
  return 0;
}
