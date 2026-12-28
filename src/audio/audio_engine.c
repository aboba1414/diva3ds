#include "audio_engine.h"
#include "probe.h"
#include <stdlib.h>
#include <string.h>
static bool load_one_sfx(Cpk *data, Adx *s, const char *name, Sfx *dst) {
  dst->pcm = NULL;
  dst->frames = 0;
  const CpkEntry *e = cpk_find(data, name);
  if (!e)
    return false;
  if (!adx_open(s, data, e) || (s->rate != RATE && s->rate != RATE / 2) ||
      s->frames == 0)
    return false;
  bool half = (s->rate == RATE / 2);
  unsigned max_src = half ? (SFX_MAX_FRAMES / 2) : SFX_MAX_FRAMES;
  unsigned want = s->frames > max_src ? max_src : s->frames;
  unsigned out_n = half ? want * 2 : want;
  int16_t *buf = malloc((size_t)out_n * 2 * sizeof *buf);
  if (!buf)
    return false;
  unsigned got = adx_read(s, buf, want);
  if (!got || s->failed) {
    free(buf);
    return false;
  }
  if (half) {
    /* 2x linear upsample from 22050 Hz to 44100 Hz in reverse order */
    for (int i = (int)got - 1; i >= 0; i--) {
      int l0 = buf[i * 2] / 3, r0 = buf[i * 2 + 1] / 3;
      int l1 = (i + 1 < (int)got) ? buf[(i + 1) * 2] / 3 : l0;
      int r1 = (i + 1 < (int)got) ? buf[(i + 1) * 2 + 1] / 3 : r0;
      buf[i * 4 + 0] = (int16_t)l0;
      buf[i * 4 + 1] = (int16_t)r0;
      buf[i * 4 + 2] = (int16_t)((l0 + l1) / 2);
      buf[i * 4 + 3] = (int16_t)((r0 + r1) / 2);
    }
    got *= 2;
  } else {
    for (unsigned i = 0; i < 2 * got; i++)
      buf[i] /= 3;
  }
  dst->pcm = buf;
  dst->frames = got;
  return true;
}
void audio_free_sfx(Audio *a) {
  for (int i = 0; i < SFX_COUNT; i++) {
    free(a->sfx[i].pcm);
    a->sfx[i].pcm = NULL;
    a->sfx[i].frames = 0;
  }
  free(a->rogo.pcm);
  a->rogo.pcm = NULL;
  a->rogo.frames = 0;
  free(a->voice.pcm);
  a->voice.pcm = NULL;
  a->voice.frames = 0;
}
bool audio_load_rogo(Audio *a, const char *root, unsigned idx) {
  free(a->rogo.pcm);
  a->rogo.pcm = NULL;
  a->rogo.frames = 0;
  char name[24];
  snprintf(name, sizeof name, "rogo%02u.adx", (idx % 9u) + 1u);
  Cpk *data = calloc(1, sizeof *data);
  if (!data)
    return false;
  bool ok = false;
  if (open_archive(data, root, 3)) {
    Adx *tmp = calloc(1, sizeof *tmp);
    if (tmp) {
      ok = load_one_sfx(data, tmp, name, &a->rogo);
      free(tmp);
    }
    cpk_close(data);
  }
  free(data);
  return ok;
}
bool audio_load_result_voice(Audio *a, const char *root, unsigned char_id,
                             unsigned rank, unsigned variant, char *out_name,
                             size_t out_sz) {
  static const char *const chars[9] = {"miku", "rin", "len",  "luka", "kait",
                                       "mei",  "nel", "haku", "saki"};
  free(a->voice.pcm);
  a->voice.pcm = NULL;
  a->voice.frames = 0;
  unsigned r = rank > 5u ? 5u : rank;
  unsigned clip = (6u - r) + (variant & 1u) * 6u;
  char name[32];
  snprintf(name, sizeof name, "result_%s%02u.aix", chars[char_id % 9u], clip);
  if (out_name && out_sz)
    snprintf(out_name, out_sz, "%s", name);
  Cpk *snd = calloc(1, sizeof *snd);
  Adx *tmp = calloc(1, sizeof *tmp);
  if (!snd || !tmp) {
    free(snd);
    free(tmp);
    return false;
  }
  bool ok = false;
  if (open_archive(snd, root, 2)) {
    const CpkEntry *e = cpk_find(snd, name);
    if (e && adx_open(tmp, snd, e) && tmp->rate == RATE && tmp->frames > 0) {
      unsigned want =
          tmp->frames > VOICE_MAX_FRAMES ? VOICE_MAX_FRAMES : tmp->frames;
      int16_t *buf = malloc((size_t)want * 2u * sizeof *buf);
      if (buf) {
        unsigned got = adx_read(tmp, buf, want);
        if (got && !tmp->failed) {
          for (unsigned i = 0; i < 2u * got; i++)
            buf[i] = (int16_t)((buf[i] * 2) / 3);
          a->voice.pcm = buf;
          a->voice.frames = got;
          ok = true;
        } else {
          free(buf);
        }
      }
    }
    cpk_close(snd);
  }
  free(tmp);
  free(snd);
  return ok;
}
bool audio_load_hit_se(Audio *a, const char *root, int idx) {
  static const char *const names[9] = {
      "EDIT_001.adx", "EDIT_004.adx", "EDIT_005.adx",
      "EDIT_006.adx", "EDIT_011.adx", "EDIT_042.adx",
      "EDIT_043.adx", "EDIT_037.adx", "EDIT_038.adx"};
  if (idx <= 0) {
    memset(a->hit, 0, sizeof a->hit);
    a->hit_frames = 0;
    a->hit_loaded = true;
    return true;
  }
  if (idx > 9)
    idx = 1;
  Cpk *data = calloc(1, sizeof *data);
  Adx *tmp = calloc(1, sizeof *tmp);
  if (!data || !tmp) {
    free(data);
    free(tmp);
    return false;
  }
  bool ok = false;
  if (open_archive(data, root, 3)) {
    const CpkEntry *e = cpk_find(data, names[idx - 1]);
    if (!e)
      e = cpk_find(data, "Button14_8.adx");
    if (e && adx_open(tmp, data, e) && tmp->rate == RATE && tmp->frames > 0) {
      unsigned want = tmp->frames > RATE ? RATE : tmp->frames;
      unsigned got = adx_read(tmp, a->hit, want);
      if (got && !tmp->failed) {
        if (got < RATE)
          memset(a->hit + got * 2u, 0, (size_t)(RATE - got) * 4u);
        for (unsigned i = 0; i < 2u * got; i++)
          a->hit[i] /= 4;
        a->hit_frames = got;
        a->hit_loaded = true;
        ok = true;
      }
    }
    cpk_close(data);
  }
  free(tmp);
  free(data);
  return ok;
}
bool audio_load_sfx(Audio *a, const char *root) {
  static const char *const names[SFX_COUNT] = {
      "se_sy_07.adx", "se_sy_01.adx", "se_sy_08.adx", "se_sy_19.adx",
      "se_sy_20.adx", "se_sy_27.adx", "se_sy_00.adx", "se_sy_25.adx",
      "se_sy_24.adx", "se_sy_22.adx", "se_sy_30.adx", "se_sy_31.adx"};
  audio_free_sfx(a);
  bool ok = audio_load_hit_se(a, root, 1);
  if (!ok)
    return false;
  Cpk *data = calloc(1, sizeof *data);
  Adx *tmp = calloc(1, sizeof *tmp);
  if (!data || !tmp) {
    free(data);
    free(tmp);
    return false;
  }
  if (!open_archive(data, root, 3)) {
    free(data);
    free(tmp);
    return false;
  }
  for (int i = 0; ok && i < SFX_COUNT; i++)
    ok = load_one_sfx(data, tmp, names[i], &a->sfx[i]);
  cpk_close(data);
  free(tmp);
  free(data);
  if (!ok)
    audio_free_sfx(a);
  return ok;
}
static const float pv_preview_start[37] = {
    51.0f, 63.0f, 53.0f, 81.0f, 50.5f, 64.0f, 0.0f,  87.0f, 86.0f, 78.0f,
    69.0f, 57.0f, 39.0f, 63.0f, 46.0f, 53.0f, 45.0f, 77.0f, 50.0f, 94.0f,
    78.0f, 75.0f, 61.0f, 49.0f, 75.0f, 70.0f, 83.0f, 66.0f, 66.5f, 80.0f,
    96.0f, 5.0f,  122.0f, 39.0f, 36.5f, 63.5f, 18.0f};
static const float pv_preview_dur[37] = {
    27.0f, 16.0f, 18.0f, 19.0f, 26.0f, 33.0f, 18.0f, 23.0f, 22.0f, 15.0f,
    22.0f, 19.0f, 13.0f, 27.0f, 29.0f, 22.0f, 26.0f, 21.0f, 25.0f, 20.0f,
    13.0f, 25.0f, 19.0f, 22.0f, 25.0f, 34.0f, 18.5f, 32.0f, 22.5f, 19.5f,
    29.0f, 29.5f, 16.0f, 24.5f, 26.0f, 31.0f, 16.0f};
static int pv_to_idx(int pv) {
  static const int ids[37] = {37, 39, 40, 41, 53, 65, 67, 68, 69, 70,
                              71, 72, 73, 74, 75, 76, 77, 78, 79, 80,
                              81, 82, 83, 84, 85, 86, 87, 88, 89, 90,
                              91, 92, 93, 94, 95, 96, 97};
  for (int i = 0; i < 37; i++)
    if (ids[i] == pv)
      return i;
  return -1;
}
static bool open_music(Audio *a, const char *root, int pv) {
  char name[40];
  cpk_close(&a->sound);
  a->preview_mode = false;
  a->preview_start = a->preview_dur = a->preview_pos = 0;
  if (pv == -1)
    strcpy(name, "BGM_TITLE_00.aix");
  else if (pv == -2)
    strcpy(name, "BGM_HOME_00.aix");
  else if (pv == -3)
    strcpy(name, "BGM_HOME_01.aix");
  else if (pv == -4)
    strcpy(name, "BGM_PLAYSTATUS_00.aix");
  else if (pv == -5)
    strcpy(name, "BGM_ROOM_00.aix");
  else if (pv == -6)
    strcpy(name, "BGM_SHOP_00.aix");
  else if (pv == -7)
    strcpy(name, "BGM_EDIT_00.aix");
  else
    snprintf(name, sizeof name, "BGM_PV_%d.aix", pv);
  if (!open_archive(&a->sound, root, 2))
    return false;
  if (!adx_open(&a->music, &a->sound, cpk_find(&a->sound, name)) ||
      a->music.rate != RATE) {
    cpk_close(&a->sound);
    return false;
  }
  return true;
}
bool audio_preview(Audio *a, const char *root, int pv) {
  if (!open_music(a, root, pv))
    return false;
  if (pv > 0) {
    int idx = pv_to_idx(pv);
    if (idx >= 0) {
      uint32_t start = (uint32_t)(pv_preview_start[idx] * (float)RATE);
      uint32_t dur = (uint32_t)(pv_preview_dur[idx] * (float)RATE);
      if (start < a->music.frames) {
        if (start > 0 && !adx_seek(&a->music, start)) {
          cpk_close(&a->sound);
          return false;
        }
        a->preview_mode = true;
        a->preview_start = start;
        a->preview_dur = dur;
        a->preview_pos = 0;
      }
    }
  }
  return true;
}
bool audio_edit_open(Audio *a, const char *root, int pv, int start_us) {
  if (!a->hit_loaded && !audio_load_hit_se(a, root, 1))
    return false;
  if (!open_music(a, root, pv))
    return false;
  if (start_us > 0) {
    uint32_t frame = (uint32_t)((int64_t)start_us * RATE / 1000000);
    if (frame >= a->music.frames)
      frame = a->music.frames ? a->music.frames - 1u : 0u;
    if (frame > 0 && !adx_seek(&a->music, frame)) {
      cpk_close(&a->sound);
      return false;
    }
  }
  a->preview_mode = false;
  return true;
}
bool audio_open(Audio *a, const char *root) { return audio_song(a, root, 67); }
bool audio_song(Audio *a, const char *root, int pv) {
  if (!a->hit_loaded && !audio_load_hit_se(a, root, 1))
    return false;
  return open_music(a, root, pv);
}
uint64_t song_time_us(uint32_t n) { return (uint64_t)n * 1000000 / RATE; }
uint32_t audio_pull(Audio *a, int16_t *out) {
  if (a->preview_mode) {
    uint32_t fade = 2u * RATE;
    uint32_t total_seg = fade + a->preview_dur + fade;
    if (a->preview_pos >= total_seg || a->music.position >= a->music.frames) {
      if (!adx_seek(&a->music, a->preview_start)) {
        a->music.failed = true;
        return 0;
      }
      a->preview_pos = 0;
    }
    uint32_t n = adx_read(&a->music, out, BLOCK);
    if (!n) {
      if (!adx_seek(&a->music, a->preview_start)) {
        a->music.failed = true;
        return 0;
      }
      a->preview_pos = 0;
      n = adx_read(&a->music, out, BLOCK);
    }
    uint32_t fade_end = fade + a->preview_dur;
    for (unsigned i = 0; i < n; i++) {
      uint32_t p = a->preview_pos + i;
      int32_t g = 24576; /* 3/4 in Q15 */
      if (p < fade)
        g = (int32_t)((p * 24576u) / fade);
      else if (p > fade_end && p < total_seg)
        g = (int32_t)(((total_seg - p) * 24576u) / fade);
      else if (p >= total_seg)
        g = 0;
      out[i * 2] = (int16_t)(((int32_t)out[i * 2] * g) >> 15);
      out[i * 2 + 1] = (int16_t)(((int32_t)out[i * 2 + 1] * g) >> 15);
    }
    a->preview_pos += n;
    return n;
  }
  uint32_t n = adx_read(&a->music, out, BLOCK);
  for (unsigned i = 0; i < 2 * n; i++)
    out[i] = out[i] * 3 / 4;
  return n;
}
void mix_hit(Audio *a, int16_t *out, unsigned n, unsigned *cursor) {
  unsigned limit = a->hit_frames ? a->hit_frames : 0u;
  if (*cursor >= limit)
    return;
  if (n > limit - *cursor)
    n = limit - *cursor;
  for (unsigned i = 0; i < 2 * n; i++) {
    int v = (int)out[i] + (int)a->hit[*cursor * 2 + i];
    out[i] = (int16_t)(v < -32768 ? -32768 : v > 32767 ? 32767 : v);
  }
  *cursor += n;
}
