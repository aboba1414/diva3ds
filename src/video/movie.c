#include "movie.h"
#include <lz4.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __3DS__
#include <3ds.h>
#endif

enum { N = 8, PIXELS = 400 * 240, PCM = 1470 * 4 };
struct Movie {
  FILE *fp;
  unsigned total;
  atomic_uint written, consumed;
  uint16_t video[N][PIXELS];
  char packed[LZ4_COMPRESSBOUND(PIXELS * 2)];
#ifdef __3DS__
  ndspWaveBuf wave[N];
  char *audio;
#else
  char audio[N * PCM];
  unsigned offset;
#endif
};

static bool fill(Movie *m) {
  while (m->written < m->total && m->written - m->consumed < N) {
    unsigned slot = m->written % N;
    uint32_t size;
    if (fread(&size, 4, 1, m->fp) != 1 || !size || size > sizeof m->packed ||
        fread(m->audio + slot * PCM, 1, PCM, m->fp) != PCM ||
        fread(m->packed, 1, size, m->fp) != size ||
        LZ4_decompress_safe(m->packed, (char *)m->video[slot], size,
                            PIXELS * 2) != PIXELS * 2)
      return false;
#ifdef __3DS__
    ndspWaveBuf *w = &m->wave[slot];
    memset(w, 0, sizeof *w);
    w->nsamples = PCM / 4;
    w->data_vaddr = m->audio + slot * PCM;
    DSP_FlushDataCache(w->data_vaddr, PCM);
    ndspChnWaveBufAdd(3, w);
#endif
    m->written++;
  }
  return true;
}

Movie *movie_open(const char *path) {
  FILE *fp = fopen(path, "rb");
  if (!fp)
    return NULL;
  uint32_t header[2];
  if (fread(header, 4, 2, fp) != 2 || memcmp(header, "DVF1", 4) || !header[1] ||
      header[1] > 18000) {
    fclose(fp);
    return NULL;
  }
  Movie *m = calloc(1, sizeof *m);
  if (!m) {
    fclose(fp);
    return NULL;
  }
  m->fp = fp;
  m->total = header[1];
#ifdef __3DS__
  m->audio = linearAlloc(N * PCM);
  if (!m->audio) {
    movie_close(m);
    return NULL;
  }
  ndspChnReset(3);
  ndspChnSetRate(3, 44100);
  ndspChnSetFormat(3, NDSP_FORMAT_STEREO_PCM16);
  float mix[12] = {1, 1};
  ndspChnSetMix(3, mix);
  ndspChnSetPaused(3, true);
#endif
  if (!fill(m)) {
    movie_close(m);
    return NULL;
  }
#ifdef __3DS__
  ndspChnSetPaused(3, false);
#endif
  return m;
}
bool movie_frame(Movie *m, uint16_t *dst) {
#ifdef __3DS__
  while (m->consumed < m->written &&
         m->wave[m->consumed % N].status == NDSP_WBUF_DONE)
    m->consumed++;
#endif
  if (!fill(m))
    return false;
  unsigned index = m->consumed;
  if (index >= m->total)
    return false;
  if (index >= m->written)
    index = m->written - 1;
  memcpy(dst, m->video[index % N], PIXELS * 2);
  return true;
}
#ifndef __3DS__
void movie_audio(Movie *m, void *dst, unsigned bytes) {
  char *p = dst;
  memset(p, 0, bytes);
  while (bytes && m->consumed < m->written) {
    unsigned n = PCM - m->offset;
    if (n > bytes)
      n = bytes;
    memcpy(p, m->audio + (m->consumed % N) * PCM + m->offset, n);
    bytes -= n;
    p += n;
    m->offset += n;
    if (m->offset == PCM) {
      m->offset = 0;
      m->consumed++;
    }
  }
}
#endif
void movie_close(Movie *m) {
  if (!m)
    return;
#ifdef __3DS__
  ndspChnWaveBufClear(3);
  if (m->audio)
    linearFree(m->audio);
#endif
  fclose(m->fp);
  free(m);
}
