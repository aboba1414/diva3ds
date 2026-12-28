#ifndef DIVA_ADX_H
#define DIVA_ADX_H
#include "cpk.h"

/* Streaming, single-track AIXF or direct CRI ADX type 3 (v4, 500 Hz).
 * Keep this object off small thread stacks. The archive must outlive it. */
typedef struct {
  Cpk *archive;
  const CpkEntry *entry;
  uint32_t rate, frames, position;
  unsigned channels;
  int coeff[2], history[2][2];
  bool aix, failed;
  uint32_t cursor, buffered, index, packet_bytes, packet_index;
  uint8_t cache[16384];
  int16_t pcm[32 * 2];
  unsigned next;
} Adx;
bool adx_open(Adx *s, Cpk *archive, const CpkEntry *entry);
bool adx_seek(Adx *s, uint32_t target_frame);
/* Returns native-rate stereo frames. Mono is duplicated. At EOF or error,
 * returns a short count. Test failed to distinguish corrupt input. */
uint32_t adx_read(Adx *s, int16_t *stereo, uint32_t frames);
#endif
