#pragma once
#include "game/game.h"
#include "igb.h"
const Texture *art_entry_layer(unsigned i);
EntryKey entry_sample(unsigned id,float t);
bool art_init(const char *root);
bool art_select(int pv);
bool art_select_edit(int pv, bool use_edit_bg);
void art_free_thumb(void);
void art_free_edit(void);
void art_close(void);
void art_refresh_controls(uint16_t *dst,const Game *g,int mode,unsigned ms);
void art_front(uint16_t *fb, const Game *g, int mode, unsigned anim_ms);
bool art_boot(uint16_t *dst, const char *root, int step, int alpha255);
void art_menu_card(uint16_t *dst, int sel, bool english);
void art_card(uint16_t *dst);
void art_loading(uint16_t *fb);
void art_play(uint16_t *fb);
void art_lyric(uint16_t *dst, unsigned id);
void art_lyric_top(uint16_t *dst, unsigned id);
void art_judge_timed(uint16_t *dst,unsigned grade,unsigned combo,int x,int y,int dt);
void art_target_intro(uint16_t *dst,int x,int y,int dt);
void art_burst(uint16_t *dst, int x, int y, int dt);
void art_judge(uint16_t *dst, unsigned grade, int x, int y);
void art_judge_combo(uint16_t *dst, unsigned grade, unsigned combo, int x,
                     int y);
void art_editor_symbol(uint16_t *dst,int x,int y,int kind);
void art_note_target(uint16_t *dst, int x, int y, int k, int kind, bool classic);
void art_note_fly(uint16_t *dst, int x, int y, int kind, bool classic);
void art_hold_ribbon(uint16_t *dst, Note n, float u_from, float u_to, int k,
                     unsigned scroll_px);
void art_grade(uint16_t *fb, unsigned grade);
void art_grade_at(uint16_t *fb, unsigned grade, int y);
void art_load_icon(uint16_t *fb, int x, int y, int frame);
void art_target_fx(uint16_t *fb, int x, int y, int kind, float u, bool classic);
bool art_prepare(int pv);
void art_hud(uint16_t *dst, const Game *g);
void art_hud_t(uint16_t *dst, const Game *g, int t_us);
void art_pause(uint16_t *dst, const Game *g);
void art_result(uint16_t *dst, const Game *g);
void art_notice(uint16_t *dst);
void art_demo(uint16_t *dst, unsigned time);
