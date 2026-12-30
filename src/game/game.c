#include "game.h"
#include "probe.h"
#include "shop_data.h"
#include <stdlib.h>
#include <time.h>
#include <stdio.h>
#include <sys/stat.h>
#ifdef __3DS__
#define SAVE_DIR "sdmc:/diva3ds/"
#else
#define SAVE_DIR "build/"
#endif
const char *profile_path(int slot) {
  static const char *paths[] = {SAVE_DIR "save.bin", SAVE_DIR "save2.bin", SAVE_DIR "save3.bin"};
  return (unsigned)slot < 3 ? paths[slot] : NULL;
}
void profile_scan(Game *g) {
  static SaveData tmp;
  for (int i=0;i<3;i++) {
    struct stat st;
    g->valid_slot[i]=save_load(&tmp,profile_path(i));
    g->occupied[i]=g->valid_slot[i] || stat(profile_path(i),&st)==0;
    g->slot_dp[i]=tmp.total_dp;
    g->slot_sec[i]=tmp.play_time_sec;
  }
}
bool profile_select(Game *g, bool fresh) {
  static SaveData tmp;
  int i=g->cursor;
  if ((unsigned)i>=3) return false;
  if (fresh) {
    if (g->occupied[i] && !(g->picker==1 && g->slot_confirm)) return false;
    save_init(&tmp);
    tmp.lang=g->save.lang;
    tmp.psp_notes=g->save.psp_notes;
    if (g->occupied[i] && !save_store(&tmp,profile_path(i))) return false;
  } else if (!save_load(&tmp,profile_path(i))) return false;
  g->save=tmp;
  g->room_sleep_at=g->room_alarm_at=g->room_wake_at=g->room_now=0;
  g->room_asleep=g->timer_ring=g->timer_save=false;
  g->queue_count=g->queue_pos=0;
  g->has_save=!fresh;
  g->profile=i;
  g->locked_row=0;
  g->home_sel=g->sel=g->mod_sel=g->saved_module=g->help_equipped=0;
  g->manual_save=g->rhythm_sel=g->room_sel=g->shop_sel=0;
  g->hit_se=1;
  g->watch_mode=g->from_tutorial=g->room_play=g->edit_active=g->preview_muted=false;
  g->diff=tmp.last_diff;
  g->sel=career_step(g,0);
  g->onboard_step=g->onboard_action=g->onboard_msg=0;
  g->slot_confirm=false;
  g->picker=g->lesson=0;
  return true;
}

#include <string.h>
static int cmp_mod(const void *a, const void *b) {
  return strcmp((const char *)a, (const char *)b);
}
const char *levels[] = {"easy", "normal", "hard", "extreme"},
           *grades[] = {"COOL", "FINE", "SAFE", "SAD", "WORST"},
           *ranks[] = {"MISS",  "CHEAP",     "STANDARD",
                       "GREAT", "EXCELLENT", "PERFECT"};
static const uint8_t pv_stars[37][4] = {
    {2, 4, 6, 8}, {2, 3, 5, 7}, {2, 4, 6, 8}, {2, 5, 7, 10}, {2, 4, 6, 8},
    {2, 4, 6, 8}, {2, 5, 7, 9}, {2, 3, 5, 8}, {3, 5, 7, 8},  {2, 4, 5, 8},
    {1, 3, 4, 6}, {2, 3, 5, 7}, {1, 3, 5, 8}, {1, 3, 6, 7},  {2, 4, 5, 7},
    {3, 5, 6, 8}, {2, 5, 7, 9}, {1, 3, 5, 7}, {3, 5, 6, 7},  {2, 4, 5, 6},
    {1, 4, 6, 9}, {2, 3, 5, 7}, {2, 4, 6, 7}, {2, 4, 5, 8},  {1, 4, 5, 7},
    {1, 4, 5, 7}, {2, 4, 5, 7}, {2, 5, 6, 8}, {3, 5, 6, 8},  {2, 5, 7, 8},
    {1, 3, 4, 6}, {2, 4, 6, 9}, {2, 4, 5, 8}, {1, 3, 5, 7},  {1, 4, 5, 7},
    {3, 4, 5, 7}, {0, 2, 3, 7}};
static const uint16_t pv_bpm[37] = {
    185, 127, 185, 200, 165, 128, 240, 195, 185, 140,  89, 240, 150,
    140, 142, 172, 220, 162, 160,  98, 159, 150, 198, 180,  85, 180,
    108, 180, 127, 195,  82, 132, 102, 160, 138, 124, 119};
unsigned song_stars(int sel, int diff) {
  if (sel < 0 || sel >= 37)
    return 1u;
  return pv_stars[sel][diff & 3];
}
unsigned song_bpm(int sel) {
  if (sel < 0 || sel >= 37)
    return 120u;
  return pv_bpm[sel];
}
unsigned song_achievement_pct(const Game *g) {
  int list[36];
  int unlocked = career_list(g, list);
  if (unlocked < 0)
    unlocked = 0;
  if (unlocked > 36)
    unlocked = 36;
  return (unsigned)(unlocked * 100) / 36u;
}
bool diff_unlocked(const Game *g, int sel, int diff) {
  if (diff < 0 || diff >= 4)
    return false;
  if (diff <= 1 || g->test_catalog)
    return true;
  if (sel < 0 || sel >= 64)
    return false;
  if (diff == 2)
    return g->save.slots[sel][1].plays > 0 && g->save.slots[sel][1].rank >= 2;
  return g->save.slots[sel][2].plays > 0 && g->save.slots[sel][2].rank >= 2;
}
unsigned calc_earned_dp(int sel, int diff, unsigned rank) {
  static const unsigned dp[4][6] = {
      {100u, 200u, 1500u, 3000u, 4000u, 5400u},
      {100u, 300u, 3000u, 5000u, 7000u, 9000u},
      {100u, 400u, 5000u, 7000u, 11000u, 22000u},
      {100u, 500u, 7000u, 10000u, 14000u, 36000u}};
  unsigned stars = song_stars(sel, diff);
  unsigned num = 10u + (stars > 0u ? stars - 1u : 0u);
  return (dp[diff & 3][rank > 5u ? 0u : rank] * num) / 10u;
}
unsigned calc_earned_dp_ex(const Game *g, int sel, int diff, unsigned rank) {
  if (g && sel >= 0 && sel < g->songs && g->pv[sel] == 97)
    return 0u;
  unsigned dp = calc_earned_dp(sel, diff, rank);
  if (g && g->help_active == 4)
    dp *= 2u; /* CHALLENGE: COOL&FINE */
  else if (g && g->help_active == 5)
    dp *= 4u; /* CHALLENGE: SURVIVAL */
  return dp;
}
void game_apply_module_id(Game *g, int mod_id) {
  if (!g || mod_id < 0 || mod_id >= g->module_count)
    return;
  g->mod_sel = mod_id + 1;
}
void game_unlock_after_song(Game *g) {
  if (!g)
    return;
  bool added_shop = false;
  /* Check room unlocks (NORMAL+ rank >= 2) */
  for (int r = 1; r < SHOP_ROOMS; r++) {
    int req = shop_room_unlock_song[r];
    if (req >= 0 && req < 64 && !(g->save.room_unlocked & (1u << r))) {
      for (int d = 1; d < 4; d++) {
        if (g->save.slots[req][d].plays > 0 &&
            g->save.slots[req][d].rank >= 2) {
          g->save.room_unlocked |= (uint16_t)(1u << r);
          g->save.room_new |= (uint16_t)(1u << r);
          added_shop = true;
          break;
        }
      }
    }
  }
  /* Direct free modules: Neru (#154 on song 10), Haku (#158 on song 14),
   * Sakine (#162 on song 5) — any difficulty clear rank >= 2 */
  static const struct {
    int song, mod;
  } free_mods[3] = {{10, 154}, {14, 158}, {5, 162}};
  for (int i = 0; i < 3; i++) {
    int s = free_mods[i].song, m = free_mods[i].mod;
    if (s < 64 && !save_bit_get(g->save.mod_owned, m)) {
      for (int d = 0; d < 4; d++) {
        if (g->save.slots[s][d].plays > 0 && g->save.slots[s][d].rank >= 2) {
          save_bit_set(g->save.mod_owned, m, true);
          save_bit_set(g->save.mod_unlocked, m, true);
          save_bit_set(g->save.mod_new, m, true);
          break;
        }
      }
    }
  }
  /* Unlock a batch of shop modules/themes/items when clearing songs so the
   * shop naturally fills with purchasable items as the player progresses. */
  unsigned total_clears = 0;
  for (int s = 0; s < g->songs && s < 64; s++) {
    if (g->pv[s] == 97)
      continue;
    for (int d = 0; d < 4; d++)
      if (g->save.slots[s][d].plays > 0 && g->save.slots[s][d].rank >= 2)
        total_clears++;
  }
  if (total_clears > 0) {
    /* Unlock themes 9..min(27, 8 + total_clears*3) */
    for (int t = 9; t < SHOP_THEMES && t < 9 + (int)total_clears * 3; t++) {
      if (!(g->save.theme_unlocked & (1u << t))) {
        g->save.theme_unlocked |= (1u << t);
        g->save.theme_new |= (1u << t);
        added_shop = true;
      }
    }
    /* Unlock shop modules progressively (plus 12 initial per clear) */
    int target_mods = 12 + (int)total_clears * 12;
    if (target_mods > SHOP_MODS)
      target_mods = SHOP_MODS;
    for (int m = 0; m < target_mods; m++) {
      if (shop_mod_price[m] > 0 && !save_bit_get(g->save.mod_unlocked, m)) {
        save_bit_set(g->save.mod_unlocked, m, true);
        save_bit_set(g->save.mod_new, m, true);
        added_shop = true;
      }
    }
    /* Unlock room items progressively */
    int fl = 5 + (int)total_clears * 6;
    if (fl > SHOP_FLOOR)
      fl = SHOP_FLOOR;
    for (int i = 0; i < fl; i++)
      if (!save_bit_get(g->save.floor_unl, i)) {
        save_bit_set(g->save.floor_unl, i, true);
        added_shop = true;
      }
    int sh = 8 + (int)total_clears * 8;
    if (sh > SHOP_SHELF)
      sh = SHOP_SHELF;
    for (int i = 0; i < sh; i++)
      if (!save_bit_get(g->save.shelf_unl, i)) {
        save_bit_set(g->save.shelf_unl, i, true);
        added_shop = true;
      }
    int wl = 8 + (int)total_clears * 9;
    if (wl > SHOP_WALL)
      wl = SHOP_WALL;
    for (int i = 0; i < wl; i++)
      if (!save_bit_get(g->save.wall_unl, i)) {
        save_bit_set(g->save.wall_unl, i, true);
        added_shop = true;
      }
  }
  if (added_shop)
    g->save.new_shop_flag = 1u;
}
unsigned module_char_id(const char *mod) {
  if (!mod || strncmp(mod, "skin", 4) != 0 || mod[4] < '0' || mod[4] > '9' ||
      mod[5] < '0' || mod[5] > '9')
    return 0u;
  unsigned id = (unsigned)(mod[4] - '0') * 10u + (unsigned)(mod[5] - '0');
  return id < 9u ? id : 0u;
}
bool catalog(Game *g, const char *root) {
  Cpk c;
  if (!open_archive(&c, root, 1))
    return false;
  g->songs = 0;
  g->hit_se = 1;
  for (int i = 1; i <= 999 && g->songs < 64; i++) {
    char name[32];
    snprintf(name, sizeof name, "pv_%d_easy.dsc", i);
    if (cpk_find(&c, name))
      g->pv[g->songs++] = i;
  }
  cpk_close(&c);
  g->module_count = 0;
  g->mod_sel = 0;
  if (open_archive(&c, root, 3)) {
    for (uint32_t i = 0; i < c.count && g->module_count < 192; i++) {
      const CpkEntry *e = &c.items[i];
      if (!e->name || strncmp(e->name, "skin", 4) != 0)
        continue;
      size_t l = strlen(e->name);
      if (l == 15 && strcmp(e->name + 10, "b.igb") == 0) {
        char head[32];
        memcpy(head, e->name, 16);
        head[10] = 'h';
        if (cpk_find(&c, head)) {
          memcpy(g->modules[g->module_count], e->name, 10);
          g->modules[g->module_count][10] = '\0';
          g->module_count++;
        }
      }
    }
    cpk_close(&c);
    if (g->module_count > 1)
      qsort(g->modules, (size_t)g->module_count, sizeof g->modules[0], cmp_mod);
  }
  return g->songs > 0;
}
void game_reset_play_state(Game *g) {
  if (!g)
    return;
  g->life = 127;
  g->result_sel = 0;
  g->last = -1;
  g->new_record = false;
  g->failed = false;
  g->prev_chance = false;
  g->result_voice_played = false;
  g->pause_sel = 0;
  /* Activate equipped Help/Challenge item (not on Tutorial PV 97, Watch, or Edit) */
  g->help_active = 0;
  g->help_charges = 0;
  g->recovery_armed = false;
  g->recovery_rem = 0;
  g->help_used_flag = false;
  if (!g->watch_mode && !g->edit_active && g->pv[g->sel] != 97 &&
      g->help_equipped >= 1 && g->help_equipped <= 5 &&
      g->save.help_stock[g->help_equipped - 1] > 0) {
    g->help_active = g->help_equipped;
    if (g->help_active == 2)
      g->help_charges = 10; /* Combo Guard */
    else if (g->help_active == 3) {
      g->recovery_armed = true; /* Recovery */
      g->recovery_rem = 255;
    } else {
      g->help_charges = 1;
    }
  }
  memset(&g->pv_state, 0, sizeof g->pv_state);
  memset(g->fx, 0, sizeof g->fx);
  g->fx_head = 0;
  g->chance_score = g->combo_bonus = g->next = g->held = g->score = g->combo =
      g->best = g->hold_tick_us = g->chance_total = g->chance_hits =
          g->chance_end_bonus = 0;
  g->chance_start_us = g->chance_end_us = -1;
  memset(g->grades, 0, sizeof g->grades);
}
bool load_chart(Game *g, const char *root) {
  if (!g || g->sel < 0 || g->sel >= g->songs || g->sel >= 64 || g->diff < 0 ||
      g->diff >= 4)
    return false;
  static int32_t buf[32768];
  Cpk c;
  if (!open_archive(&c, root, 1))
    return false;
  char name[40];
  snprintf(name, sizeof name, "pv_%d_%s.dsc", g->pv[g->sel], levels[g->diff]);
  const CpkEntry *e = cpk_find(&c, name);
  bool ok = e && !(e->size % 4) &&
            cpk_extract(&c, e, buf, sizeof buf, NULL, 0) &&
            dsc_parse(&g->chart, buf, e->size / 4);
  cpk_close(&c);
  game_reset_play_state(g);
  return ok;
}
bool load_edit_chart(Game *g, const char *root, const char *edit_dir,
                     bool prefer_custom) {
  bool ok = load_chart(g, root);
  g->edit_has_custom =
      (edit_dir && g->sel >= 0 && g->sel < g->songs)
          ? edit_chart_exists(edit_dir, g->pv[g->sel])
          : false;
  if (prefer_custom && g->edit_has_custom && edit_dir) {
    if (edit_chart_load(edit_dir, g->pv[g->sel], &g->chart))
      ok = true;
    else
      g->edit_has_custom = false;
  }
  g->edit_dirty = false;
  g->edit_exit_after_save = false;
  g->edit_playing = false;
  int bpm = (int)song_bpm(g->sel);
  if (bpm < 60)
    bpm = 60;
  if (bpm > 300)
    bpm = 300;
  g->edit_bpm = bpm;
  g->help_active = 0;
  g->help_charges = 0;
  g->recovery_armed = false;
  g->recovery_rem = 0;
  g->help_used_flag = false;
  game_reset_play_state(g);
  if (g->chart.count > 0) {
    g->note_index = 0;
    int cur = g->chart.notes[0].hit;
    if (cur < 0)
      cur = 0;
    if (cur > 600000000)
      cur = 600000000;
    g->edit_cursor_us = cur;
  } else {
    g->note_index = 0;
    g->edit_cursor_us = 1000000;
  }
  g->edit_play_base_us = g->edit_cursor_us;
  return ok;
}
static unsigned flush_chance_bonus(Game *g) {
  unsigned n = g->chance_total;
  if (!n)
    return 0;
  unsigned hits = g->chance_hits;
  unsigned bonus = 0;
  if (hits >= n)
    bonus = 50000u;
  else if (hits >= (n * 90u + 99u) / 100u)
    bonus = 40000u;
  else if (hits >= (n * 85u + 99u) / 100u)
    bonus = 15000u;
  else if (hits >= (n * 80u + 99u) / 100u)
    bonus = 10000u;
  g->score += bonus;
  g->chance_score += bonus;
  g->chance_total = 0;
  g->chance_hits = 0;
  return bonus;
}
static bool chart_chance_at(const Chart *c, int us) {
  bool on = false;
  for (unsigned i = 0; i < c->event_count; i++) {
    PvEvent e = c->events[i];
    if (e.time > us)
      break;
    if (e.kind == EV_CHANCE)
      on = e.id != 0;
  }
  return on;
}
static void result(Game *g, int grade, int t) {
  static const unsigned points[] = {500u, 300u, 100u, 50u, 0u};
  /* Apply active Help / Challenge item transform before scoring/life */
  if (g->help_active == 1 && (grade == 3 || grade == 4)) {
    /* HELP: Play Assist — SAD/WORST -> SAFE */
    grade = 2;
    g->help_used_flag = true;
  } else if (g->help_active == 2 && g->help_charges > 0 &&
             (grade == 2 || grade == 3)) {
    /* HELP: Combo Guard — up to 10x SAFE/SAD -> FINE */
    grade = 1;
    g->help_charges--;
    g->help_used_flag = true;
  } else if (g->help_active == 4 && grade > 1) {
    /* CHALLENGE: COOL&FINE — SAFE/SAD/WORST -> WORST */
    grade = 4;
  }
  bool in_chance = g->next < g->chart.count
                       ? chart_chance_at(&g->chart, g->chart.notes[g->next].hit)
                       : g->pv_state.chance;
  g->grades[grade]++;
  g->score += points[grade];
  if (in_chance) {
    g->chance_total++;
    if (grade < 2)
      g->chance_hits++;
    g->score += points[grade];
    g->chance_score += points[grade];
  }
  g->last = grade;
  g->when = t;
  if (g->next < g->chart.count) {
    Note hn = g->chart.notes[g->next];
    g->fx[g->fx_head++ & 7u] =
        (HitFx){hn.x, hn.y, t, (uint8_t)hn.kind, (uint8_t)grade};
  }
  g->combo = grade < 2 ? g->combo + 1 : 0;
  if (g->combo > g->best)
    g->best = g->combo;
  if (grade < 2) {
    unsigned tier = g->combo / 10u;
    if (tier > 5u)
      tier = 5u;
    unsigned cb = tier * 50u;
    g->combo_bonus += cb;
    g->score += cb;
  }
  if (!in_chance) {
    static const int delta_easy[5] = {5, 5, 0, -3, -5};
    static const int delta_norm[5] = {2, 1, 0, -5, -10};
    int d = (g->diff == 0 ? delta_easy : delta_norm)[grade];
    if (g->help_active == 5) {
      /* CHALLENGE: Survival — no recovery, 3x loss */
      if (grade < 3)
        d = 0;
      else
        d *= 3;
    }
    int nl = (int)g->life + d;
    if (nl <= 0 && g->help_active == 3 && g->recovery_armed) {
      /* HELP: Recovery — refill life to full once */
      g->recovery_armed = false;
      g->help_used_flag = true;
      nl = 255;
    }
    g->life = (unsigned)(nl < 0 ? 0 : nl > 255 ? 255 : nl);
  }
  g->next++;
}
bool judge(Game *g, int t, unsigned down, unsigned up, unsigned held) {
  dsc_state_at(&g->chart, t, &g->pv_state);
  if (!g->prev_chance && g->pv_state.chance) {
    g->chance_start_us = t;
    g->chance_end_bonus = 0;
    g->chance_end_us = -1;
  }
  bool next_in_chance = g->next < g->chart.count &&
                        chart_chance_at(&g->chart, g->chart.notes[g->next].hit);
  if (g->prev_chance && !g->pv_state.chance && g->chance_total &&
      !next_in_chance) {
    g->chance_end_bonus = flush_chance_bonus(g);
    g->chance_end_us = t;
  }
  g->prev_chance = g->pv_state.chance;
  unsigned active_hold = g->held & (held | (held >> 4));
  if (active_hold && g->next < g->chart.count) {
    int ht = (g->chart.duration > 0 && t > g->chart.duration)
                 ? g->chart.duration
                 : t;
    if (!g->hold_tick_us) {
      g->hold_tick_us = (unsigned)(ht > 0 ? ht : 1);
    } else {
      while (ht - (int)g->hold_tick_us >= 60000) {
        g->hold_tick_us += 60000u;
        g->score += 10u;
      }
    }
  } else if (!g->held) {
    g->hold_tick_us = 0;
  }
  bool hit = false;
  while (g->next < g->chart.count) {
    Note n = g->chart.notes[g->next];
    int dt = t - n.hit;
    unsigned key = 1u << (n.kind % 4), pair = key | (key << 4);
    if (dt > 130000) {
      g->held &= ~key;
      result(g, 4, t);
      continue;
    }
    if (n.release && (!(g->held & key) || (!(held & pair) && !(up & pair)))) {
      g->held &= ~key;
      result(g, 4, t);
      continue;
    }
    if (dt < -130000) {
      if (n.release && (up & pair) && !(held & pair)) {
        g->held &= ~key;
        result(g, 4, t);
      }
      break;
    }
    if (n.release) {
      if (!(up & pair) || held & pair)
        break;
      g->held &= ~key;
    } else if (n.kind >= 4 && n.kind < 8) {
      if ((held & pair) != pair || !(down & pair))
        break;
    } else {
      if (!(down & pair))
        break;
      if (n.kind >= 8) {
        g->held |= key;
        if (!g->hold_tick_us)
          g->hold_tick_us = (unsigned)(t > 0 ? t : 1);
      }
    }
    if (dt < 0)
      dt = -dt;
    result(g, dt <= 30000 ? 0 : dt <= 70000 ? 1 : dt <= 100000 ? 2 : 3, t);
    hit = true;
    break;
  }
  next_in_chance = g->next < g->chart.count &&
                   chart_chance_at(&g->chart, g->chart.notes[g->next].hit);
  if (g->chance_total && !g->pv_state.chance && !next_in_chance) {
    g->chance_end_bonus = flush_chance_bonus(g);
    g->chance_end_us = t;
  } else if (g->next >= g->chart.count && g->chance_total) {
    g->chance_end_bonus = flush_chance_bonus(g);
    g->chance_end_us = t;
  }
  return hit;
}
unsigned clear_rate_x100(const Game *g) {
  unsigned total = g->chart.count;
  if (!total)
    return 0;
  unsigned hits = g->grades[0] + g->grades[1];
  unsigned r = (unsigned)(((uint64_t)hits * 10000u) / total);
  if (hits > 0 && r < 100u)
    r = 100u;
  return r > 10000u ? 10000u : r;
}
unsigned clear_rank(const Game *g) {
  unsigned total = g->chart.count;
  if (!total || g->failed)
    return 0;
  unsigned hits = g->grades[0] + g->grades[1];
  unsigned rank = 1;
  if (hits == total && g->grades[4] == 0)
    rank = 5;
  else if (hits >= (total * 97u + 99u) / 100u)
    rank = 4;
  else if (hits >= (total * 95u + 99u) / 100u)
    rank = 3;
  else if (hits >= (total * 85u + 99u) / 100u)
    rank = 2;
  /* HELP: Play Assist caps clear rank at CHEAP (1) */
  if (g->help_active == 1 && rank > 1u)
    rank = 1u;
  return rank;
}
unsigned touch_key(int x, int y) {
  int a = (x - 160) * 3, b = (y - 120) * 4;
  return 1u << (a > b ? (a > -b ? 1 : 0) : (a > -b ? 2 : 3));
}
/* Free Play order. Four parallel chains, each clear unlocks the next
 * song in that column. Save slots remain indexed by archive catalog. */
static int career_order(const Game *g, int out[36], bool placeholders) {
  static const int ids[36] = {94, 84, 86, 78, 91, 83, 72, 74, 80, 53, 73, 39,
                              87, 70, 71, 85, 88, 96, 65, 75, 93, 40, 79, 68,
                              69, 76, 82, 89, 67, 92, 81, 37, 41, 77, 90, 95};
  int index[98], n = 0;
  for (int i = 0; i < 98; i++)
    index[i] = -1;
  for (int i = 0; i < g->songs; i++)
    if ((unsigned)g->pv[i] < 98)
      index[g->pv[i]] = i;
  for (int i = 0; i < 36; i++) {
    int s = index[ids[i]];
    if (s < 0)
      continue;
    bool open = i < 4 || g->test_catalog;
    /* Retain access to previously played charts from earlier saves. */
    for (int d = 0; d < 4; d++)
      if (g->save.slots[s][d].plays)
        open = true;
    if (!open && i >= 4) {
      int prev = index[ids[i - 4]];
      if (prev >= 0)
        for (int d = 0; d < 4; d++)
          if (g->save.slots[prev][d].rank >= 2 && g->save.slots[prev][d].plays)
            open = true;
    }
    if (open || placeholders) out[n++] = open ? s : -1;
  }
  return n;
}
int career_rows(const Game *g, int out[36]) {
  return career_order(g,out,true);
}
int career_list(const Game *g, int out[36]) {
  return career_order(g,out,false);
}
int career_step(const Game *g, int delta) {
  int list[36], n = career_list(g, list);
  if (!n)
    return g->sel;
  for (int i = 0; i < n; i++)
    if (list[i] == g->sel) {
      int nxt = i + delta;
      if (nxt < 0)
        nxt = 0;
      if (nxt >= n)
        nxt = n - 1;
      return list[nxt];
    }
  return list[0];
}
void select_song(Game *g, unsigned down) {
  if (g->songs <= 0)
    return;
  g->sel = (g->sel + g->songs + !!(down & 64) - !!(down & 16)) % g->songs;
  g->diff = (g->diff + 4 + !!(down & 32) - !!(down & 128)) % 4;
  if (g->module_count > 0 && (down & (256u | 512u))) {
    int n = g->module_count + 1;
    g->mod_sel = (g->mod_sel + n + !!(down & 512u) - !!(down & 256u)) % n;
  }
}
int game_effective_time(const Game *g, int raw_us) {
  return raw_us + (int)g->save.audio_offset_ms * 1000;
}
bool adjust_options(Game *g, bool inc_off, bool dec_off, bool toggle_nofail) {
  int old_off = g->save.audio_offset_ms;
  uint8_t old_nf = g->save.no_fail;
  if (inc_off && !dec_off)
    g->save.audio_offset_ms += 5;
  else if (dec_off && !inc_off)
    g->save.audio_offset_ms -= 5;
  if (toggle_nofail)
    g->save.no_fail = !g->save.no_fail;
  save_clamp_settings(&g->save);
  return g->save.audio_offset_ms != old_off || g->save.no_fail != old_nf;
}

void result_begin(Game *g, bool lost) {
  static const unsigned phase_ms[6] = {3000, 3500, 2100, 2000, 2500, 1500};
  g->failed = lost;
  g->result_rank = clear_rank(g);
  g->result_phase1_ms = phase_ms[g->result_rank];
  g->help_open = false;
  g->result_sel = lost ? 1 : 0;
  g->result_ms = 0;
  g->result_skip = g->result_voice_played = false;
  if (g->edit_active) {
    g->earned_dp = 0;
  } else {
    g->earned_dp = calc_earned_dp_ex(g, g->sel, g->diff, g->result_rank);
    if (g->earned_dp > DP_LIMIT - g->save.total_dp)
      g->earned_dp = DP_LIMIT - g->save.total_dp;
    g->save.total_dp += g->earned_dp;
    if (g->save.cumulative_dp + g->earned_dp <= 99999999u)
      g->save.cumulative_dp += g->earned_dp;
    else
      g->save.cumulative_dp = 99999999u;
    /* Consume equipped Help/Challenge item (non-tutorial) */
    if (g->help_active >= 1 && g->help_active <= 5 && g->pv[g->sel] != 97) {
      int id = g->help_active - 1;
      if (g->save.help_stock[id] > 0)
        g->save.help_stock[id]--;
      if (id < 3 && g->save.help_uses < 999u)
        g->save.help_uses++;
      g->help_equipped = 0;
    }
    /* Clear one-shot default character flag on song finish */
    if (g->save.default_char_flag) {
      g->save.default_char_flag = 0u;
      g->mod_sel = 0;
    }
  }
}
enum ResultAction result_action(Game *g, unsigned down) {
  unsigned panel = (g->result_phase1_ms ? g->result_phase1_ms : 3000u) + 2750u;
  if (g->result_ms < panel)
    return RESULT_WAIT;
  if (!g->result_skip && g->result_ms < panel + 2300) {
    if (g->result_ms < panel + 1300 && (down & 6))
      g->result_skip = true;
    return RESULT_WAIT;
  }
  if (g->help_open || (g->failed && g->result_sel == 0 && (down & 2))) {
    if (down & 6)
      g->help_open = !g->help_open;
    return down & 6 ? RESULT_MOVE : RESULT_WAIT;
  }
  int count = g->failed ? 3 : 2;
  if (down & (32 | 128)) {
    g->result_sel = (g->result_sel + ((down & 32) ? 1 : count - 1)) % count;
    return RESULT_MOVE;
  }
  if ((down & 1) || ((down & 2) && g->result_sel == count - 2))
    return RESULT_RETRY;
  if ((down & 4) || ((down & 2) && g->result_sel == count - 1))
    return RESULT_BACK;
  return RESULT_WAIT;
}

void room_clock(Game *g, int64_t now, int minute, int second) {
  g->room_now=now;
  if (g->save.wake_minute_plus_one && !g->room_wake_at) {
    int delta=(g->save.wake_minute_plus_one-1-minute)*60-second;
    g->room_wake_at=now+delta+(delta<=0?86400:0);
  }
  if (g->room_sleep_at && now>=g->room_sleep_at) {
    g->room_sleep_at=0;
    g->room_asleep=true;
    g->room_play=g->room_paused=false;
  }
  if (g->room_alarm_at && now>=g->room_alarm_at) {
    g->room_alarm_at=0;
    g->room_asleep=false;
    g->timer_ring=true;
  }
  if (g->room_wake_at && now>=g->room_wake_at) {
    g->room_wake_at=0;
    g->room_asleep=false;
    if (g->save.wake_song<g->songs) {
      g->room_track=g->save.wake_song;
      g->room_play=true;
      g->room_queue=g->room_paused=false;
      g->transport=4;
    }
    g->timer_ring=true;
  }
}
void room_tick(Game *g,bool testing) {
  time_t now=time(NULL);
  if (now<=0) return;
  if (g->timer_save) {
    if (!testing && !save_store(&g->save,profile_path(g->profile)))
      g->shop_sfx=3;
    g->timer_save=false;
  }
  if (g->room_now==now && (!g->save.wake_minute_plus_one || g->room_wake_at)) return;
  struct tm *tm=localtime(&now);
  if (tm) room_clock(g,now,tm->tm_hour*60+tm->tm_min,tm->tm_sec);
}

void video_load(Game *g, const char *path) {
  g->graphics=VIDEO_STEREO;
  g->fps60=false;
  FILE *fp=fopen(path,"r");
  if (!fp) return;
  unsigned preset,fps;
  if (fscanf(fp,"D3V1 %u %u",&preset,&fps)==2 &&
      preset<VIDEO_COUNT && (fps==30 || fps==60)) {
    g->graphics=preset;
    g->fps60=fps==60;
  }
  fclose(fp);
}

bool video_store(const Game *g, const char *path) {
  FILE *fp=fopen(path,"w");
  if (!fp) return false;
  int n=fprintf(fp,"D3V1 %u %u\n",g->graphics,g->fps60?60u:30u);
  return fclose(fp)==0 && n>0;
}
