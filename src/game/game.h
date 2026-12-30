#pragma once
#include "dsc.h"
#include "save.h"
typedef struct {
  int x, y, when;
  uint8_t kind, grade;
} HitFx;
enum { INTRO_MS = 8000 }; /* ope00 camera_01: 241 keys at 30 Hz */
typedef struct {
  Chart chart;
  SaveData save;
  PvState pv_state;
  char modules[192][12];
  HitFx fx[8];
  unsigned fx_head;
  int pv[64], songs, sel, diff, module_count, mod_sel, pause_sel;
  int rhythm_sel, result_sel, home_sel, confirm_sel, title_sel, hit_se,
      option_sel;
  unsigned entry_ms;
  unsigned graphics;
  bool fps60;
  bool test_catalog;
  bool title_menu, room_play, help_open, from_tutorial;
  int saved_module, note_index, return_from_module;
  int profile, cursor, picker, lesson;
  int locked_row; // One-based Free Play cursor, zero when sel is highlighted.
  bool slot_confirm;
  unsigned practice_keys, practice_ms, intro_ms, slot_dp[3], slot_sec[3];
  bool occupied[3], valid_slot[3], practice_hold;
  int onboard_step, onboard_action, onboard_msg;
  bool has_save, preview_muted, watch_mode;
  /* M29: Shop, Room, Char/Module, Help Items, Records, Edit, Ad-Hoc, Popups */
  int help_equipped, help_active, help_charges, help_list_sel;
  bool recovery_armed, help_used_flag, pv_rank_overlay;
  unsigned recovery_rem;
  int shop_stage, shop_cat, shop_tab, shop_sel, shop_sub;
  unsigned shop_msg_ms;
  int shop_sfx; /* 1=buy, 2=no_buy, 3=err */
  int room_sel, room_menu_sel, room_sub, room_juke_sel, room_track, room_theme_sel;
  int room_item_cat, room_item_sel, visual_sel;
  int timer_value, timer_field;
  bool room_asleep, timer_ring, timer_save;
  int64_t room_now, room_sleep_at, room_alarm_at, room_wake_at;
  bool room_view_only, room_paused, room_repeat, room_queue;
  int music_menu, transport, queue_pos, queue_count, queue[37];
  int char_sel, mod_list_sel;
  int rec_sel, rec_sub;
  int edit_sel, adhoc_sel, data_step;
  /* M30/M31: Working Edit Mode state */
  bool edit_active, edit_dirty, edit_has_custom;
  bool edit_save_req, edit_del_req, edit_exit_after_save, edit_playing;
  uint8_t edit_mode_choice, edit_sub, edit_kind, edit_snap;
  int edit_return_mode;
  int edit_cursor_us, edit_play_base_us, edit_bpm;
  char edit_msg[48];
  unsigned edit_msg_ms;
  int opt_autosave_entry;
  int popup_kind, popup_ret_mode, popup_arg;
  unsigned chance_score, combo_bonus, earned_dp, result_ms;
  int manual_save;
  unsigned hold_tick_us, chance_total, chance_hits, result_rank,
      result_phase1_ms, chance_end_bonus;
  int chance_start_us, chance_end_us;
  unsigned next, combo, best, score, life, grades[5], held;
  int last, when;
  bool new_record, failed, result_skip, prev_chance, result_voice_played;
} Game;
const char *profile_path(int slot);
void profile_scan(Game *g);
bool profile_select(Game *g, bool fresh);
enum {
  POPUP_NONE = 0,
  POPUP_SHOP_NEW = 1,
  POPUP_SHOP_EXIT = 2,
  POPUP_HOME_GO = 3,
  POPUP_HOME_TITLE = 4,
  POPUP_HOME_SAVE_OK = 5,
  POPUP_HOME_SAVE_FAIL = 6,
  POPUP_ROOM_ENTER = 7,
  POPUP_ROOM_EXIT = 8,
  POPUP_REC_EXIT = 9,
  POPUP_OPT_AUTOSAVE_ON = 10,
  POPUP_OPT_NO_SYS = 11,
  POPUP_OPT_INSTALL_MISS = 12,
  POPUP_OPT_IMPORT = 13,
  POPUP_OPT_TRANSFER = 14,
  POPUP_EDIT_GO = 15,
  POPUP_ADHOC_NA = 16,
  POPUP_DEFAULT_CHAR = 17,
  POPUP_ROOM_TIMER = 18,
  POPUP_ROOM_GIFT_OK = 19,
  POPUP_DATA_DONE = 20,
  POPUP_SAVE_CONFIRM = 21,
  POPUP_EDIT_SAVE_EXIT = 22, POPUP_MUSIC_ENTER, POPUP_MUSIC_DELETE
};
enum { MUSIC_PLAYER=3, MUSIC_MENU=6, MUSIC_LIST, MUSIC_EDIT, TIMER_SETUP, WAKE_LIST };
void room_clock(Game *g, int64_t now, int minute, int second);
void room_tick(Game *g, bool testing);
int room_songs(const Game *g, int out[37]);
void room_finished(Game *g, bool failed);
extern const char *levels[4], *grades[5], *ranks[6];
bool catalog(Game *g, const char *root);
void game_reset_play_state(Game *g);
bool load_chart(Game *g, const char *root);
bool load_edit_chart(Game *g, const char *root, const char *edit_dir,
                     bool prefer_custom);
bool judge(Game *g, int us, unsigned down, unsigned up, unsigned held);
int game_effective_time(const Game *g, int raw_us);
bool adjust_options(Game *g, bool inc_off, bool dec_off, bool toggle_nofail);
unsigned clear_rate_x100(const Game *g);
unsigned clear_rank(const Game *g);
unsigned song_stars(int sel, int diff);
unsigned song_bpm(int sel);
unsigned song_achievement_pct(const Game *g);
bool diff_unlocked(const Game *g, int sel, int diff);
unsigned calc_earned_dp(int sel, int diff, unsigned rank);
unsigned calc_earned_dp_ex(const Game *g, int sel, int diff, unsigned rank);
void game_unlock_after_song(Game *g);
void game_apply_module_id(Game *g, int mod_id);
unsigned module_char_id(const char *mod);
unsigned touch_key(int x, int y);
int career_rows(const Game *g, int out[36]);
int career_list(const Game *g, int out[36]);
int career_step(const Game *g, int delta);
void select_song(Game *g, unsigned down);

enum ResultAction { RESULT_WAIT, RESULT_MOVE, RESULT_RETRY, RESULT_BACK };
void result_begin(Game *g, bool lost);
enum ResultAction result_action(Game *g, unsigned down);

enum { VIDEO_STEREO, VIDEO_PERFORMANCE, VIDEO_QUALITY, VIDEO_COUNT };
enum { OPT_GRAPHICS=11, OPT_FPS, OPTION_COUNT };
void video_load(Game *g, const char *path);
bool video_store(const Game *g, const char *path);
