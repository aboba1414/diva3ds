#include "adx.h"
#include <string.h>
static uint32_t u16(const uint8_t *p) { return (unsigned)p[0] * 256 + p[1]; }
static uint32_t u32(const uint8_t *p) { return (u16(p) << 16) | u16(p + 2); }

static bool take(Adx *s, void *buf, uint32_t n) {
  uint8_t *dst = buf;
  while (n) {
    if (s->index == s->buffered) {
      uint32_t len = s->entry->stored - s->cursor;
      if (len > sizeof s->cache)
        len = sizeof s->cache;
      if (!len || !cpk_read(s->archive, s->entry, s->cursor, s->cache, len))
        return false;
      s->index = 0;
      s->buffered = len;
    }
    uint32_t part = s->buffered - s->index;
    if (part > n)
      part = n;
    memcpy(dst, s->cache + s->index, part);
    s->index += part;
    s->cursor += part;
    n -= part;
    dst += part;
  }
  return true;
}

static bool packet(Adx *s, uint32_t index) {
  uint8_t h[16];
  if (!take(s, h, sizeof h) || memcmp(h, "AIXP", 4) || h[8] != 0 || h[9] != 1 ||
      u32(h + 12) != index)
    return false;
  uint32_t n = u16(h + 10);
  if (!n || u32(h + 4) != 8 + n || n > s->entry->stored - s->cursor)
    return false;
  s->packet_bytes = n;
  return true;
}

bool adx_open(Adx *s, Cpk *archive, const CpkEntry *entry) {
  memset(s, 0, sizeof *s);
  s->failed = true;
  if (!entry || entry->stored != entry->size)
    return false;
  s->archive = archive;
  s->entry = entry;
  uint8_t h[40];
  if (!take(s, h, 40))
    return false;
  if (!memcmp(h, "AIXF", 4)) {
    s->aix = true;
    if (u32(h + 4) != 0x17f8 || u16(h + 24) != 1 || entry->size < 0x1800)
      return false;
    s->cursor = 0x1800;
    s->index = s->buffered = 0;
    if (!packet(s, UINT32_MAX) || s->packet_bytes != 40 || !take(s, h, 40))
      return false;
    s->packet_bytes = 0;
  }
  if (u16(h) != 0x8000 || u16(h + 2) != 36 || h[4] != 3 || h[5] != 18 ||
      h[6] != 4 || (h[7] != 1 && h[7] != 2) || u16(h + 16) != 500 ||
      u16(h + 18) != 0x0400 || memcmp(h + 34, "(c)CRI", 6))
    return false;
  s->channels = h[7];
  s->frames = u32(h + 12);
  s->rate = u32(h + 8);
  if (!s->frames ||
      ((s->frames + 31ull) / 32) * 18 * s->channels > entry->size - s->cursor)
    return false;
  if (s->aix && (s->channels != 2 || s->rate != 44100))
    return false;
  /* Q12 predictor coefficients for ADX's 500 Hz high-pass filter. */
  switch (s->rate) {
  case 44100:
    s->coeff[0] = 7334;
    s->coeff[1] = -3283;
    break;
  case 22050:
    s->coeff[0] = 6569;
    s->coeff[1] = -2634;
    break;
  case 11025:
    s->coeff[0] = 5288;
    s->coeff[1] = -1707;
    break;
  default:
    return false;
  }
  s->next = 32;
  s->failed = false;
  return true;
}

static bool decode(Adx *s) {
  unsigned size = 18 * s->channels;
  if (s->aix) {
    if (!s->packet_bytes && !packet(s, s->packet_index++))
      return false;
    if (s->packet_bytes % size || s->packet_bytes < size)
      return false;
    s->packet_bytes -= size;
  }
  uint8_t block[36];
  if (!take(s, block, size))
    return false;
  for (unsigned ch = 0; ch < s->channels; ch++) {
    const uint8_t *p = block + ch * 18;
    int scale = u16(p);
    if (scale & 0x8000)
      return false;
    int x = s->history[ch][0], y = s->history[ch][1];
    for (unsigned i = 0; i < 32; i++) {
      unsigned b = p[2 + i / 2];
      int nibble = (i & 1) ? (b & 15) : (b >> 4);
      if (nibble >= 8)
        nibble -= 16;
      int prediction = (s->coeff[0] * x + s->coeff[1] * y) >> 12;
      int v = nibble * scale + prediction;
      if (v > 32767)
        v = 32767;
      if (v < -32768)
        v = -32768;
      s->pcm[i * 2 + ch] = (int16_t)v;
      y = x;
      x = v;
    }
    s->history[ch][0] = x;
    s->history[ch][1] = y;
  }
  if (s->channels == 1)
    for (unsigned j = 0; j < 32; j++)
      s->pcm[2 * j + 1] = s->pcm[2 * j];
  s->next = 0;
  return true;
}

bool adx_seek(Adx *s, uint32_t target_frame) {
  if (s->failed || target_frame >= s->frames)
    return false;
  uint32_t target_blk = target_frame / 32u;
  uint32_t preroll = target_blk > 16u ? 16u : target_blk;
  uint32_t blk = target_blk - preroll;
  unsigned size = 18u * s->channels;
  if (s->aix) {
    uint32_t pkt = blk / 69u;
    uint32_t in_pkt = blk % 69u;
    uint64_t pkt_off = 0x1838ull + (uint64_t)pkt * 2500ull;
    if (pkt_off + 16ull + (uint64_t)(in_pkt + 1u) * size >
        (uint64_t)s->entry->stored) {
      s->failed = true;
      return false;
    }
    s->cursor = (uint32_t)pkt_off;
    s->index = s->buffered = 0;
    if (!packet(s, pkt) || (s->packet_bytes % size) != 0 ||
        (uint64_t)(in_pkt + 1u) * size > s->packet_bytes) {
      s->failed = true;
      return false;
    }
    s->cursor = (uint32_t)(pkt_off + 16ull + (uint64_t)in_pkt * size);
    s->packet_bytes -= in_pkt * size;
    s->packet_index = pkt + 1u;
  } else {
    uint64_t blk_off = 40ull + (uint64_t)blk * size;
    if (blk_off + size > (uint64_t)s->entry->stored) {
      s->failed = true;
      return false;
    }
    s->cursor = (uint32_t)blk_off;
  }
  s->index = s->buffered = 0;
  s->next = 32u;
  memset(s->history, 0, sizeof s->history);
  s->position = blk * 32u;
  uint32_t skip = target_frame - s->position;
  int16_t tmp[64 * 2];
  while (skip) {
    uint32_t step = skip > 64u ? 64u : skip;
    if (adx_read(s, tmp, step) != step) {
      s->failed = true;
      return false;
    }
    skip -= step;
  }
  return true;
}

uint32_t adx_read(Adx *s, int16_t *dst, uint32_t n) {
  if (s->failed || !dst)
    return 0;
  if (n > s->frames - s->position)
    n = s->frames - s->position;
  uint32_t done = 0;
  while (done < n) {
    if (s->next == 32 && !decode(s)) {
      s->failed = true;
      break;
    }
    uint32_t m = 32 - s->next;
    if (m > n - done)
      m = n - done;
    memcpy(dst + 2 * done, s->pcm + s->next * 2, m * 4);
    done += m;
    s->next += m;
    s->position += m;
  }
  return done;
}
