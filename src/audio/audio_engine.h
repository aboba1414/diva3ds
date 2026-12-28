#pragma once
#include "adx.h"
enum {
  RATE = 44100,
  BLOCK = 1024,
  DEPTH = 12,
  SFX_MOVE = 0,
  SFX_OK = 1,
  SFX_CANCEL = 2,
  SFX_CLEAR = 3,
  SFX_TICK = 4,
  SFX_STAMP = 5,
  SFX_TITLE_OK = 6,
  SFX_POPUP = 7,
  SFX_TAB = 8,
  SFX_ERR = 9,
  SFX_BUY = 10,
  SFX_NO_BUY = 11,
  SFX_COUNT = 12,
  SFX_MAX_FRAMES = 3 * RATE,
  VOICE_MAX_FRAMES = 5 * RATE
};
typedef struct {
  int16_t *pcm;
  unsigned frames;
} Sfx;
typedef struct {
  Cpk sound;
  Adx music;
  int16_t hit[2 * RATE];
  unsigned hit_frames;
  Sfx sfx[SFX_COUNT];
  Sfx rogo;
  Sfx voice;
  bool hit_loaded;
  bool preview_mode;
  uint32_t preview_start, preview_dur, preview_pos;
} Audio;
bool audio_load_sfx(Audio *a, const char *root);
bool audio_load_rogo(Audio *a, const char *root, unsigned idx);
bool audio_load_result_voice(Audio *a, const char *root, unsigned char_id,
                             unsigned rank, unsigned variant, char *out_name,
                             size_t out_sz);
bool audio_load_hit_se(Audio *a, const char *root, int idx);
void audio_free_sfx(Audio *a);
bool audio_preview(Audio *a, const char *root, int pv);
bool audio_edit_open(Audio *a, const char *root, int pv, int start_us);
bool audio_song(Audio *a, const char *root, int pv);
bool audio_open(Audio *a, const char *root);
uint64_t song_time_us(uint32_t frames);
uint32_t audio_pull(Audio *a, int16_t *out);
void mix_hit(Audio *a, int16_t *out, unsigned frames, unsigned *cursor);
