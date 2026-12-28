#include "audio/audio_engine.h"
#include "probe.h"
#include <assert.h>
#include <string.h>
#include <zlib.h>
static Audio a;
static Adx s;
static unsigned decode(void) {
  int16_t buf[2 * 997];
  unsigned n, crc = 0;
  while ((n = adx_read(&s, buf, 997)))
    crc = crc32(crc, (void *)buf, 4 * n);
  assert(!s.failed && s.position == s.frames);
  return crc;
}
static void malformed(void) {
  // Corrupt only the decoder's private cache after the ADX header.
  assert(s.aix && s.index + 16 < s.buffered);
  s.cache[s.index + 15] = 1;
  int16_t pair[2];
  assert(!adx_read(&s, pair, 1) && s.failed && !s.position);
}
int main(int argc, char **argv) {
  assert(argc >= 2);
  bool full = argc > 2;
  for (int k = 2; k <= 3; k++) {
    Cpk c;
    assert(open_archive(&c, argv[1], k));
    unsigned count = 0;
    for (unsigned i = 0; i < c.count; i++) {
      CpkEntry *e = c.items + i;
      if (k == 3 && !strstr(e->name, ".adx"))
        continue;
      assert(adx_open(&s, &c, e));
      count++;
      unsigned expected = k == 2          ? (e->id == 6 ? 0x603a8c82 : 0)
                          : e->id == 0    ? 0x14b90457
                          : e->id == 4    ? 0x774587bb
                          : e->id == 2224 ? 0x6aa5dff9
                                          : 0;
      if (full || expected) {
        unsigned crc = decode();
        assert(!expected || crc == expected);
      }
      if (k == 2 && e->id == 6) {
        assert(adx_open(&s, &c, e));
        malformed();
      }
    }
    printf("%s %u %s PASS\n", archives[k], count, full ? "decoded" : "headers");
    assert(count == (k == 2 ? 156 : 244));
    cpk_close(&c);
  }
  for (int id = 37; id <= 97; id += 60) {
    assert(audio_preview(&a,argv[1],id) && a.preview_mode);
    int16_t preview[2 * BLOCK];
    unsigned signal=0;
    for (int n=0;n<120;n++) {
      assert(audio_pull(&a,preview)==BLOCK);
      for (int i=0;i<2*BLOCK;i++)
        if (preview[i]>100 || preview[i]<-100) ++signal;
    }
    assert(signal && !a.music.failed);
    cpk_close(&a.sound);
    printf("PV%d preview PCM PASS\n",id);
  }
  assert(audio_open(&a, argv[1]));
  int16_t buf[BLOCK * 2];
  unsigned cursor = RATE;
  int peak = 0;
  while (a.music.position < a.music.frames) {
    if (cursor == RATE)
      cursor = 0;
    unsigned n = audio_pull(&a, buf);
    assert(n);
    mix_hit(&a, buf, n, &cursor);
    for (unsigned i = 0; i < 2 * n; i++) {
      int v = buf[i];
      if (v < 0)
        v = -v;
      if (v > peak)
        peak = v;
    }
  }
  assert(peak > 0 && peak < 32767);
  assert(song_time_us(a.music.position) == 142000000 &&
         song_time_us(RATE) == 1000000 && song_time_us(1) == 22);
  printf("mix peak=%d clock PASS\n", peak);
  cpk_close(&a.sound);
}
