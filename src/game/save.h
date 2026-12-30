#pragma once
#include <stdbool.h>
#include <stdint.h>
enum { SAVE_MAGIC = 0x56533344u, SAVE_VERSION = 5u, DP_LIMIT = 9999999u };
typedef struct {
  uint32_t score;
  uint16_t best_combo, rate_x100;
  uint8_t rank, plays;
} SaveSlot;
typedef struct {
  uint32_t magic, version;
  SaveSlot slots[64][4];
  int16_t audio_offset_ms;
  uint8_t no_fail, lang;
  uint8_t autosave, psp_notes, sleep_minutes, wake_song;
  uint32_t total_dp;
  /* V5 additions */
  uint8_t pv_bgm_vol, sys_bgm_vol, se_vol, install_data;
  uint8_t help_stock[5];
  uint8_t new_shop_flag, last_diff, default_char_flag, active_room;
  uint8_t mod_owned[21], mod_unlocked[21], mod_new[21];
  uint16_t room_owned, room_unlocked, room_new;
  uint32_t theme_owned, theme_unlocked, theme_new;
  uint8_t floor_stock[41], shelf_stock[65], wall_stock[72];
  uint8_t floor_unl[6], shelf_unl[9], wall_unl[9];
  uint8_t char_mod[9], room_theme[9];
  uint32_t cumulative_dp, play_time_sec;
  uint16_t help_uses, wake_minute_plus_one;
  uint32_t crc;
} SaveData;
void save_init(SaveData *s);
void save_clamp_settings(SaveData *s);
bool save_load(SaveData *s, const char *path);
bool save_delete_slot(const char *path);
bool save_store(SaveData *s, const char *path);
bool save_update(SaveData *s, int song_idx, int diff, uint32_t score,
                 uint16_t combo, uint16_t rate_x100, uint8_t rank);
bool save_bit_get(const uint8_t *bits, int idx);
void save_bit_set(uint8_t *bits, int idx, bool val);
bool save_shop_item_unlocked(const SaveData *s, int sc, int id);
int save_shop_item_stock(const SaveData *s, int sc, int id);
int save_shop_item_max(int sc);
bool save_shop_grant(SaveData *s, int sc, int id);
