#ifndef __3DS__
#define _POSIX_C_SOURCE 200809L
#endif
#include "save.h"
#include "shop_data.h"
#include <stddef.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
static uint32_t crc32_bytes(const void *data, size_t n) {
  const uint8_t *p = (const uint8_t *)data;
  uint32_t c = 0xffffffffu;
  for (size_t i = 0; i < n; i++) {
    c ^= p[i];
    for (int k = 0; k < 8; k++)
      c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
  }
  return ~c;
}
bool save_bit_get(const uint8_t *bits, int idx) {
  if (!bits || idx < 0)
    return false;
  return (bits[idx >> 3] & (1u << (idx & 7))) != 0;
}
void save_bit_set(uint8_t *bits, int idx, bool val) {
  if (!bits || idx < 0)
    return;
  if (val)
    bits[idx >> 3] |= (uint8_t)(1u << (idx & 7));
  else
    bits[idx >> 3] &= (uint8_t)~(1u << (idx & 7));
}
static uint8_t clamp_vol(uint8_t v) {
  if (v > 100u)
    v = 100u;
  return (uint8_t)((v / 10u) * 10u);
}
void save_clamp_settings(SaveData *s) {
  if (s->audio_offset_ms < -150)
    s->audio_offset_ms = -150;
  if (s->audio_offset_ms > 150)
    s->audio_offset_ms = 150;
  s->no_fail = !!s->no_fail;
  if (s->total_dp > DP_LIMIT)
    s->total_dp = DP_LIMIT;
  if (s->cumulative_dp > 99999999u)
    s->cumulative_dp = 99999999u;
  s->lang = s->lang ? 1u : 0u;
  s->autosave = s->autosave ? 1u : 0u;
  if (s->psp_notes > 1u) s->psp_notes = 1u;
  /* V5 reserved these bytes as zero. Keep zero as the disabled state. */
  if (s->sleep_minutes>60 || s->sleep_minutes%5) s->sleep_minutes=0;
  s->pv_bgm_vol = clamp_vol(s->pv_bgm_vol);
  s->sys_bgm_vol = clamp_vol(s->sys_bgm_vol);
  s->se_vol = clamp_vol(s->se_vol);
  s->install_data = s->install_data ? 1u : 0u;
  for (int i = 0; i < 5; i++)
    if (s->help_stock[i] > 9u)
      s->help_stock[i] = 9u;
  if (s->last_diff > 3u)
    s->last_diff = 3u;
  s->default_char_flag = s->default_char_flag ? 1u : 0u;
  if (s->active_room >= SHOP_ROOMS)
    s->active_room = 0u;
  for (int i = 0; i < SHOP_FLOOR; i++)
    if (s->floor_stock[i] > 9u)
      s->floor_stock[i] = 9u;
  for (int i = 0; i < SHOP_SHELF; i++)
    if (s->shelf_stock[i] > 9u)
      s->shelf_stock[i] = 9u;
  for (int i = 0; i < SHOP_WALL; i++)
    if (s->wall_stock[i] > 9u)
      s->wall_stock[i] = 9u;
  for (int i = 0; i < SHOP_CHARS; i++) {
    if (s->char_mod[i] >= shop_char_cnt[i])
      s->char_mod[i] = 0u;
    if (s->room_theme[i] >= SHOP_THEMES)
      s->room_theme[i] = (uint8_t)i;
  }
  if (s->help_uses > 999u)
    s->help_uses = 999u;
  if (s->wake_minute_plus_one>1440 || s->wake_song>=37)
    s->wake_minute_plus_one=s->wake_song=0;
}
void save_init(SaveData *s) {
  memset(s, 0, sizeof *s);
  s->magic = SAVE_MAGIC;
  s->version = SAVE_VERSION;
  s->autosave = 1u;
  s->psp_notes = 1u;
  s->pv_bgm_vol = 70u;
  s->sys_bgm_vol = 70u;
  s->se_vol = 70u;
  s->install_data = 0u;
  s->last_diff = 1u;
  /* Default owned/unlocked 6 Crypton original modules */
  static const int def_mods[6] = {0, 80, 97, 110, 127, 140};
  for (int i = 0; i < 6; i++) {
    save_bit_set(s->mod_owned, def_mods[i], true);
    save_bit_set(s->mod_unlocked, def_mods[i], true);
  }
  /* Miku room owned & unlocked by default */
  s->room_owned = 1u;
  s->room_unlocked = 1u;
  /* Default 9 cyber-spot themes owned & unlocked */
  s->theme_owned = 0x1ffu;
  s->theme_unlocked = 0x1ffu;
  /* First floor/shelf/wall item unlocked in Shop */
  s->floor_unl[0] = 1u;
  s->shelf_unl[0] = 1u;
  s->wall_unl[0] = 1u;
  for (int i = 0; i < SHOP_CHARS; i++) {
    s->char_mod[i] = 0u;
    s->room_theme[i] = (uint8_t)i;
  }
  s->crc = crc32_bytes(s, offsetof(SaveData, crc));
}
static bool load_one(SaveData *s, const char *path) {
  FILE *f = path ? fopen(path, "rb") : NULL;
  if (!f) {
    save_init(s);
    return false;
  }
  size_t got = fread(s, 1, sizeof *s, f);
  int extra = fgetc(f);
  fclose(f);
  const size_t off_v2_crc = offsetof(SaveData, autosave);
  const size_t off_v3_dp = offsetof(SaveData, autosave);
  const size_t off_v3_crc = offsetof(SaveData, total_dp);
  const size_t off_v4_dp = offsetof(SaveData, total_dp);
  const size_t off_v4_crc = offsetof(SaveData, pv_bgm_vol);
  // Migrate V2 (3088 B), V3 (3092 B), V4 (3096 B) -> V5
  if (extra == EOF && s->magic == SAVE_MAGIC &&
      ((got == off_v2_crc + 4u && s->version == 2u) ||
       (got == off_v3_crc + 4u && s->version == 3u) ||
       (got == off_v4_crc + 4u && s->version == 4u))) {
    uint32_t ver = s->version, old_crc = 0, old_dp = 0;
    uint8_t old_as = 1u;
    size_t crc_off = ver == 2u   ? off_v2_crc
                     : ver == 3u ? off_v3_crc
                                 : off_v4_crc;
    memcpy(&old_crc, (const uint8_t *)s + crc_off, 4u);
    if (old_crc == crc32_bytes(s, crc_off)) {
      SaveSlot old_slots[64][4];
      memcpy(old_slots, s->slots, sizeof old_slots);
      int16_t old_off = s->audio_offset_ms;
      uint8_t old_nf = s->no_fail, old_lang = s->lang;
      if (ver == 3u)
        memcpy(&old_dp, (const uint8_t *)s + off_v3_dp, 4u);
      else if (ver == 4u) {
        old_as = s->autosave;
        memcpy(&old_dp, (const uint8_t *)s + off_v4_dp, 4u);
      }
      save_init(s);
      memcpy(s->slots, old_slots, sizeof old_slots);
      s->audio_offset_ms = old_off;
      s->no_fail = old_nf;
      s->lang = old_lang;
      s->autosave = old_as;
      s->total_dp = old_dp;
      s->cumulative_dp = old_dp;
      save_clamp_settings(s);
      s->crc = crc32_bytes(s, offsetof(SaveData, crc));
      return true;
    }
  }
  if (got != sizeof *s || extra != EOF || s->magic != SAVE_MAGIC ||
      s->version != SAVE_VERSION ||
      s->crc != crc32_bytes(s, offsetof(SaveData, crc))) {
    save_init(s);
    return false;
  }
  save_clamp_settings(s);
  return true;
}
bool save_load(SaveData *s, const char *path) {
  if (load_one(s, path))
    return true;
  if (!path)
    return false;
  char alt[260];
  const char *suffix[] = {".bak", ".old", ".tmp"};
  for (unsigned i = 0; i < 3; i++) {
    int n = snprintf(alt, sizeof alt, "%s%s", path, suffix[i]);
    if (n > 0 && n < (int)sizeof alt && load_one(s, alt))
      return true;
  }
  return false;
}
// Retire recovery copies first. A failed cleanup must not remove the primary.
bool save_delete_slot(const char *path) {
  if (!path || !*path) return false;
  const char *suffix[]={".tmp",".old",".bak",""};
  for (int i=0;i<4;i++) {
    char file[260];
    int n=snprintf(file,sizeof file,"%s%s",path,suffix[i]);
    if (n<0 || n>=(int)sizeof file) return false;
    if (unlink(file)!=0 && errno!=ENOENT) return false;
  }
  return true;
}
bool save_store(SaveData *s, const char *path) {
  if (!path)
    return false;
  char tmp[256];
  if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp)
    return false;
  save_clamp_settings(s);
  s->magic = SAVE_MAGIC;
  s->version = SAVE_VERSION;
  s->crc = crc32_bytes(s, offsetof(SaveData, crc));
  FILE *f = fopen(tmp, "wb");
  if (!f)
    return false;
  bool ok = fwrite(s, 1, sizeof *s, f) == sizeof *s;
  if (ok && (fflush(f) != 0 || fsync(fileno(f)) != 0))
    ok = false;
  if (fclose(f) != 0)
    ok = false;
  if (!ok) {
    remove(tmp);
    return false;
  }
  if (rename(tmp, path) != 0) {
    /* Real 3DS sdmc: FSUSER_RenameFile can fail if destination exists. */
    char bak[260];
    // Preserve an existing recovery copy until the new primary is in place.
    snprintf(bak, sizeof bak, "%s.bak", path);
    char old[260];
    snprintf(old, sizeof old, "%s.old", path);
    const char *slot = access(bak, F_OK) == 0 ? old : bak;
    if (access(slot, F_OK) == 0 || rename(path, slot) != 0)
      return false;
    if (rename(tmp, path) != 0) {
      rename(slot, path);
      return false;
    }
    remove(bak);
    remove(old);
  }
  return true;
}
bool save_update(SaveData *s, int song_idx, int diff, uint32_t score,
                 uint16_t combo, uint16_t rate_x100, uint8_t rank) {
  if (song_idx < 0 || song_idx >= 64 || diff < 0 || diff >= 4)
    return false;
  SaveSlot *sl = &s->slots[song_idx][diff];
  bool record = sl->plays == 0 || score > sl->score;
  if (sl->plays < 255)
    sl->plays++;
  if (score > sl->score)
    sl->score = score;
  if (combo > sl->best_combo)
    sl->best_combo = combo;
  if (rate_x100 > sl->rate_x100)
    sl->rate_x100 = rate_x100;
  if (rank > sl->rank)
    sl->rank = rank;
  return record;
}
int save_shop_item_max(int sc) { return (sc >= 0 && sc <= 3) ? 9 : 1; }
bool save_shop_item_unlocked(const SaveData *s, int sc, int id) {
  if (!s || id < 0)
    return false;
  if (sc == 0 && id < SHOP_FLOOR)
    return save_bit_get(s->floor_unl, id);
  if (sc == 1 && id < SHOP_SHELF)
    return save_bit_get(s->shelf_unl, id);
  if (sc == 2 && id < SHOP_WALL)
    return save_bit_get(s->wall_unl, id);
  if (sc == 3 && id < SHOP_HELP)
    return true;
  if (sc == 4 && id < SHOP_ROOMS)
    return (s->room_unlocked & (1u << id)) != 0;
  if (sc == 5 && id < SHOP_THEMES)
    return (s->theme_unlocked & (1u << id)) != 0;
  if (sc >= 6 && sc < 15) {
    int ch = sc - 6;
    if (id < (int)shop_char_cnt[ch])
      return save_bit_get(s->mod_unlocked, shop_char_start[ch] + id);
  }
  return false;
}
int save_shop_item_stock(const SaveData *s, int sc, int id) {
  if (!s || id < 0)
    return 0;
  if (sc == 0 && id < SHOP_FLOOR)
    return s->floor_stock[id];
  if (sc == 1 && id < SHOP_SHELF)
    return s->shelf_stock[id];
  if (sc == 2 && id < SHOP_WALL)
    return s->wall_stock[id];
  if (sc == 3 && id < SHOP_HELP)
    return s->help_stock[id];
  if (sc == 4 && id < SHOP_ROOMS)
    return (s->room_owned & (1u << id)) ? 1 : 0;
  if (sc == 5 && id < SHOP_THEMES)
    return (s->theme_owned & (1u << id)) ? 1 : 0;
  if (sc >= 6 && sc < 15) {
    int ch = sc - 6;
    if (id < (int)shop_char_cnt[ch])
      return save_bit_get(s->mod_owned, shop_char_start[ch] + id) ? 1 : 0;
  }
  return 0;
}
bool save_shop_grant(SaveData *s, int sc, int id) {
  if (!s || id < 0)
    return false;
  if (sc == 0 && id < SHOP_FLOOR) {
    if (s->floor_stock[id] >= 9u)
      return false;
    s->floor_stock[id]++;
    return true;
  }
  if (sc == 1 && id < SHOP_SHELF) {
    if (s->shelf_stock[id] >= 9u)
      return false;
    s->shelf_stock[id]++;
    return true;
  }
  if (sc == 2 && id < SHOP_WALL) {
    if (s->wall_stock[id] >= 9u)
      return false;
    s->wall_stock[id]++;
    return true;
  }
  if (sc == 3 && id < SHOP_HELP) {
    if (s->help_stock[id] >= 9u)
      return false;
    s->help_stock[id]++;
    return true;
  }
  if (sc == 4 && id < SHOP_ROOMS) {
    if (s->room_owned & (1u << id))
      return false;
    s->room_owned |= (uint16_t)(1u << id);
    s->room_new |= (uint16_t)(1u << id);
    return true;
  }
  if (sc == 5 && id < SHOP_THEMES) {
    if (s->theme_owned & (1u << id))
      return false;
    s->theme_owned |= (1u << id);
    s->theme_new |= (1u << id);
    return true;
  }
  if (sc >= 6 && sc < 15) {
    int ch = sc - 6;
    if (id >= (int)shop_char_cnt[ch])
      return false;
    int mid = shop_char_start[ch] + id;
    if (save_bit_get(s->mod_owned, mid))
      return false;
    save_bit_set(s->mod_owned, mid, true);
    save_bit_set(s->mod_new, mid, true);
    return true;
  }
  return false;
}
