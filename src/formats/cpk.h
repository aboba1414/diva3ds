#ifndef DIVA_CPK_H
#define DIVA_CPK_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
  const char *dir, *name; /* owned by Cpk until cpk_close */
  uint32_t id, offset, stored, size;
} CpkEntry;

typedef struct {
  FILE *file;
  uint8_t *toc;
  CpkEntry *items;
  uint32_t count;
} Cpk;

/* One owner per archive. Open before use and close before reopening.
 * Calls sharing a FILE cursor must be serialized. */
bool cpk_open(Cpk *c, const char *path);
void cpk_close(Cpk *c);
const CpkEntry *cpk_id(const Cpk *c, uint32_t id);
const CpkEntry *cpk_find(const Cpk *c, const char *path);
/* Bounded random access to stored bytes. Use entries from this archive. */
bool cpk_read(Cpk *c, const CpkEntry *entry, size_t pos, void *dst, size_t n);
/* For packed data, supply separate scratch of at least entry->stored bytes. */
bool cpk_extract(Cpk *c, const CpkEntry *entry, void *dst, size_t capacity,
                 void *scratch, size_t scratch_size);
bool crilayla_decode(const uint8_t *src, size_t n, uint8_t *out,
                     size_t expected);
#endif
