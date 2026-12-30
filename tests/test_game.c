#define _POSIX_C_SOURCE 200809L
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include "audio/audio_engine.h"
#include "game/game.h"
#include "render/art.h"
#include "render/ui.h"
#include <assert.h>
#include <string.h>
static Game g;
static Audio a;
static void boundaries(void) {
  static uint16_t top[400*240];
  assert(ui_touch(BOOT,82,120)==2 && ui_touch(BOOT,238,120)==4);
  assert(!ui_touch(BOOT,82,220) && !ui_touch(BOOT,160,120));
  ui_teleport(top,1300);
  assert(top[200*240+120]==0xffff && !top[200*240] && !top[200*240+239]);
  RhythmTouch touch={0};
  unsigned r[16]={0}, pulse=0;
  assert(!rhythm_touch_read(&touch,r,6,&pulse));
  r[14]=248u | (120u<<16); r[15]=1;
  assert(!rhythm_touch_read(&touch,r,0,&pulse) && pulse==2);
  pulse=0;
  assert(!rhythm_touch_read(&touch,r,0,&pulse) && !pulse);
  r[2]=r[6]=r[14]; r[3]=r[7]=1;
  assert(rhythm_touch_read(&touch,r,1,&pulse)==2 && pulse==2);
  pulse=0;
  assert(rhythm_touch_read(&touch,r,3,&pulse)==2 && pulse==2);
  r[8]=160u | (119u<<16); r[9]=1; pulse=0;
  assert(rhythm_touch_read(&touch,r,4,&pulse)==2 && !pulse);
  r[10]=160u | (60u<<16); r[11]=1;
  assert(rhythm_touch_read(&touch,r,5,&pulse)==1 && pulse==1);
  assert(touch_key(160, 10) == 1 && touch_key(319, 120) == 2 &&
         touch_key(160, 235) == 4 && touch_key(0, 120) == 8);
  const int dt[] = {30000, 30001, 70000, 70001, 100000, 100001, 130000, 130001};
  for (unsigned i = 0; i < 8; i++) {
    g.chart.count = 1;
    g.chart.notes[0] = (Note){.hit = 200000};
    g.next = 0;
    judge(&g, 200000 + dt[i], 1, 0, 1);
    assert(g.last == (int)(i + 1) / 2);
  }
  g.chart.notes[0].kind = 4;
  g.next = 0;
  assert(!judge(&g, 200000, 1, 0, 1));
  assert(judge(&g, 200001, 16, 0, 17));
  g.chart.count = 2;
  g.next = 0;
  g.chart.notes[0].kind = 8;
  g.chart.notes[1] = (Note){.hit = 500000, .kind = 8, .release = true};
  assert(judge(&g, 200000, 1, 0, 1));
  assert(!judge(&g, 250000, 0, 1, 0) && g.last == 4 && !g.held);
  g.next = 0;
  judge(&g, 900000, 0, 0, 0);
  assert(g.next == 2);
  // Two taps and two releases inside a single HID poll, including a W.
  touch=(RhythmTouch){0};
  memset(r,0,sizeof r);
  pulse=0;
  rhythm_touch_read(&touch,r,0,&pulse);
  r[2]=r[6]=248u|(120u<<16);
  r[3]=r[7]=1;
  assert(!rhythm_touch_read(&touch,r,4,&pulse) && touch.count==4);
  g.next=0;
  g.chart.notes[0]=(Note){.hit=200000,.kind=1};
  g.chart.notes[1]=(Note){.hit=260000,.kind=5};
  assert(rhythm_judge_batch(&g,230000,&touch,0,0,0) && g.next==2);
  rhythm_touch_read(&touch,r,4,&pulse);
  assert(!touch.count);
  g.next=1;
  assert(!rhythm_judge_batch(&g,260000,&touch,2,2,0));
  assert(rhythm_judge_batch(&g,260000,&touch,34,32,0));
  int32_t bad[] = {1, 0, 25, 6, 0, 1};
  assert(!dsc_parse(&g.chart, bad, 6));
  bad[3] = 48;
  assert(!dsc_parse(&g.chart, bad, 6));
  bad[3] = 1;
  bad[4] = -1;
  assert(!dsc_parse(&g.chart, bad, 6));
}
static void slot_tests(void) {
  char tmp[]="/tmp/diva-slot-XXXXXX",cwd[4096];
  assert(getcwd(cwd,sizeof cwd) && mkdtemp(tmp));
  assert(chdir(tmp)==0 && mkdir("build",0700)==0);
  static Game f;
  save_init(&f.save);
  video_load(&f,"video.cfg");
  assert(f.graphics==VIDEO_STEREO && !f.fps60);
  f.option_sel=10;
  for (unsigned i=0;i<VIDEO_COUNT;i++) {
    assert(front_input(&f,OPTIONS,64,0,0,0)==OPTIONS && f.option_sel==OPT_GRAPHICS);
    front_input(&f,OPTIONS,32,0,0,0);
    assert(f.graphics==(i+1)%VIDEO_COUNT);
    front_input(&f,OPTIONS,64,0,0,0);
    assert(f.option_sel==OPT_FPS);
    for(int j=0;j<2;j++) {
      front_input(&f,OPTIONS,2,0,0,0);
      assert(f.fps60==!j && video_store(&f,"video.cfg"));
      f.graphics=99;
      video_load(&f,"video.cfg");
      assert(f.graphics==(i+1)%VIDEO_COUNT && f.fps60==!j);
    }
    f.option_sel=10;
  }
  unlink("video.cfg");
  f.option_sel=0;
  f.save.total_dp=333;
  assert(save_store(&f.save,profile_path(2)));
  f.save.total_dp=222;
  assert(save_store(&f.save,profile_path(1)));
  profile_scan(&f);
  f.cursor=1;
  f.picker=1;
  assert(front_input(&f,ONBOARD,2,0,0,0)==ONBOARD && f.slot_confirm);
  assert(front_input(&f,ONBOARD,4,0,0,0)==ONBOARD && !f.slot_confirm);
  profile_scan(&f);
  assert(f.slot_dp[1]==222);
  front_input(&f,ONBOARD,2,0,0,0);
  front_input(&f,ONBOARD,2,0,0,0);
  profile_scan(&f);
  assert(f.valid_slot[1] && !f.slot_dp[1] && !f.picker);
  f.picker=2;
  assert(save_store(&f.save,"build/save2.bin.bak"));
  assert(save_store(&f.save,"build/save2.bin.old"));
  assert(save_store(&f.save,"build/save2.bin.tmp"));
  front_input(&f,ONBOARD,1,0,0,0);
  front_input(&f,ONBOARD,4,0,0,0);
  assert(f.occupied[1] && !f.slot_confirm);
  front_input(&f,ONBOARD,1,0,0,0);
  assert(f.slot_confirm);
  front_input(&f,ONBOARD,2,0,0,0);
  assert(!f.occupied[1] && !f.valid_slot[1] && f.slot_dp[2]==333);
  assert(save_delete_slot(profile_path(2)) && rmdir("build")==0);
  assert(chdir(cwd)==0 && rmdir(tmp)==0);
}
int main(int argc, char **argv) {
  slot_tests();
  assert(argc == 2 && catalog(&g, argv[1]) && g.songs == 37);
  g.cursor=1;
  g.save.lang=1;
  g.save.total_dp=1600;
  g.save.slots[0][0].plays=2;
  g.occupied[1]=true;
  assert(!profile_select(&g,true) && g.save.total_dp==1600);
  g.occupied[1]=false;
  assert(profile_select(&g,true) && g.profile==1 && !g.save.total_dp &&
         g.save.lang==1 && !g.save.slots[0][0].plays);
  assert(front_input(&g,RHYTHM,2,0,0,0)==ONBOARD && g.lesson==1);
  for(int i=0;i<8;i++)
    assert(front_input(&g,ONBOARD,1u<<i,0,0,0)==ONBOARD && g.lesson==i+2);
  g.practice_keys=2;
  assert(front_input(&g,ONBOARD,2,0,0,0)==ONBOARD && g.lesson==9);
  g.practice_keys=34;
  assert(front_input(&g,ONBOARD,32,0,0,0)==ONBOARD && g.lesson==10);
  g.practice_keys=4;
  assert(front_input(&g,ONBOARD,4,0,0,0)==ONBOARD && g.practice_hold);
  g.practice_keys=0;
  assert(front_input(&g,ONBOARD,0,0,0,0)==ONBOARD && g.lesson==10);
  g.practice_keys=4;
  assert(front_input(&g,ONBOARD,4,0,0,0)==ONBOARD && g.practice_hold);
  g.practice_ms=600;
  g.practice_keys=0;
  assert(front_input(&g,ONBOARD,0,0,0,0)==ONBOARD && g.lesson==11);
  assert(front_input(&g,ONBOARD,2,0,0,0)==CONFIRM && g.pv[g.sel]==97);
  g.from_tutorial=false;
  g.profile=0;
  int rows[36];
  assert(career_rows(&g,rows)==36);
  for(int i=0;i<36;i++) assert((rows[i]>=0)==(i<4));
  g.sel=rows[3];
  for(int i=4;i<36;i++){
    assert(front_input(&g,MENU,64,0,0,0)==MENU && g.locked_row==i+1);
    assert(g.sel==rows[3]);
    assert(front_input(&g,MENU,2,0,0,0)==MENU);
    assert(front_input(&g,MENU,1,0,0,0)==MENU && !g.watch_mode);
    assert(front_input(&g,MENU,8,0,0,0)==MENU && !g.preview_muted);
  }
  assert(front_input(&g,MENU,64,0,0,0)==MENU && g.locked_row==36);
  for(int i=0;i<32;i++) assert(front_input(&g,MENU,16,0,0,0)==MENU);
  assert(!g.locked_row && g.sel==rows[3]);
  assert(front_input(&g,MENU,64,0,0,0)==MENU && g.locked_row==5);
  assert(front_input(&g,MENU,4,0,0,0)==RHYTHM && !g.locked_row);
  int list[36];
  assert(career_list(&g, list) == 4);
  assert(g.pv[list[0]] == 94 && g.pv[list[1]] == 84 && g.pv[list[2]] == 86 &&
         g.pv[list[3]] == 78);
  g.sel = list[0];
  assert(career_step(&g, -1) == list[0]);
  g.save.slots[g.sel][2] = (SaveSlot){.plays = 1, .rank = 1};
  assert(career_list(&g, list) == 4);
  for (int i = 0; i < 32; i++) {
    g.save.slots[list[i]][i % 4] = (SaveSlot){.plays = 1, .rank = 2};
    assert(career_list(&g, list) == 5 + i);
    for (int j = 0; j <= 4 + i; j++) {
      assert(g.pv[list[j]] != 97);
      for (int k = 0; k < j; k++)
        assert(list[k] != list[j]);
    }
  }
  assert(g.pv[list[4]] == 91 && g.pv[list[35]] == 95);
  g.sel = list[35];
  assert(career_step(&g, 1) == list[35]);
  save_init(&g.save);
  g.sel = 0;
  g.home_sel = 0;
  assert(front_input(&g, HOME, 16, 0, 0, 0) == HOME && g.home_sel == 0);
  assert(front_input(&g, HOME, 4, 0, 0, 0) == HOME);
  g.home_sel = HOME_TITLE;
  assert(front_input(&g, HOME, 64, 0, 0, 0) == HOME &&
         g.home_sel == HOME_TITLE);
  assert(front_input(&g, HOME, 2, 0, 0, 0) == HOME &&
         g.popup_kind == POPUP_HOME_TITLE);
  assert(front_input(&g, HOME, 2, 0, 0, 0) == TITLE && !g.title_menu);
  g.home_sel = HOME_SAVE;
  assert(front_input(&g, HOME, 2, 0, 0, 0) == HOME &&
         g.popup_kind == POPUP_SAVE_CONFIRM);
  assert(front_input(&g, HOME, 2, 0, 0, 0) == HOME && g.manual_save == 2);
  g.manual_save = 0;
  g.test_catalog = true;
  assert(ui_touch(HOME, 55, 155)==16 && ui_touch(HOME, 55, 205)==64);
  assert(ui_touch(HOME, 180, 205)==0);
  static const int dest[] = {RHYTHM,  MODULE, ROOM,      SHOP,
                             RECORDS, EDIT,   LINK_MENU, OPTIONS};
  for (int i = 0; i < 8; i++) {
    g.home_sel = i;
    assert(front_input(&g, HOME, ui_touch(HOME, 255, 155), 0, 0, 0) == dest[i]);
    assert(front_input(&g, dest[i], ui_touch(dest[i], 200, 220), 0, 0, 0) ==
           HOME);
  }
  g.test_catalog = false;
  /* M29: Real Shop purchase test (Help Item #0 = 1000 DP) */
  g.save.total_dp = 2500;
  g.shop_stage = 1;
  g.shop_cat = 3; /* Help Items */
  g.shop_tab = 0;
  g.shop_sel = 0;
  g.shop_sub = 0;
  assert(front_input(&g, SHOP, 2, 0, 0, 0) == SHOP && g.shop_sub == 2);
  assert(front_input(&g, SHOP, 2, 0, 0, 0) == SHOP &&
         g.save.total_dp == 1500 && g.save.help_stock[0] == 1 &&
         g.shop_sfx == 1);
  g.shop_sfx = 0;
  /* M29: Help/Challenge multipliers */
  g.sel = 0;
  g.diff = 1;
  unsigned base_dp = calc_earned_dp(0, 1, 2);
  g.help_active = 4;
  assert(calc_earned_dp_ex(&g, 0, 1, 2) == base_dp * 2u);
  g.help_active = 5;
  assert(calc_earned_dp_ex(&g, 0, 1, 2) == base_dp * 4u);
  g.help_active = 0;
  g.home_sel = 0;
  assert(ui_touch(MENU, 0, 0) == 0 && ui_touch(MENU, 240, 133) == 512);
  assert(ui_touch(RESULT, 180, 198) == 128);
  assert(ui_touch(PAUSED, 112, 195) == 64);
  unsigned total = 0, late = 0, early = 0, reverse = 0;
  for (g.sel = 0; g.sel < g.songs; g.sel++) {
    assert(audio_song(&a, argv[1], g.pv[g.sel]));
    for (g.diff = 0; g.diff < 4; g.diff++) {
      assert(load_chart(&g, argv[1]));
      total += g.chart.count;
      for (unsigned i = 0; i < g.chart.count; i++) {
        Note n = g.chart.notes[i];
        int t = n.hit - g.chart.start * 10;
        late += t > (int)song_time_us(a.music.frames);
        early += t < 0;
        reverse += i && n.hit < g.chart.notes[i - 1].hit;
        unsigned key = 1 << (n.kind % 4);
        if (n.kind >= 4 && n.kind < 8)
          key |= key << 4;
        if (n.release)
          judge(&g, n.hit, 0, key, 0);
        else
          judge(&g, n.hit, key, 0, key);
      }
      assert(g.grades[0] == g.chart.count);
    }
    cpk_close(&a.sound);
  }
  printf("events=%u late=%u early=%u reverse=%u\n", total, late, early,
         reverse);
  assert(total == 59019 && !late && !early && !reverse);
  boundaries();
  g.chart.count = 1;
  g.grades[0] = 1;
  g.grades[1] = g.grades[4] = 0;
  result_begin(&g, true);
  assert(g.failed && g.result_rank == 0 && g.result_sel == 1);
  assert(result_action(&g, 2) == RESULT_WAIT && !g.result_skip);
  g.result_ms = 5750;
  assert(result_action(&g, 2) == RESULT_WAIT && g.result_skip);
  assert(result_action(&g, 2) == RESULT_RETRY);
  assert(result_action(&g, 32) == RESULT_MOVE &&
         result_action(&g, 2) == RESULT_BACK);
  result_begin(&g, false);
  assert(!g.failed && g.result_rank == 5 && !g.result_ms && !g.result_skip);
  g.result_ms = 6550;
  assert(result_action(&g, 2) == RESULT_RETRY);
  assert(result_action(&g, 128) == RESULT_MOVE &&
         result_action(&g, 2) == RESULT_BACK);

  /* M30: Hold-note disappearance regression (release.spawn > start.hit) */
  if (art_init(argv[1])) {
    static uint16_t top_buf[400 * 240], bot_buf[320 * 240];
    transparent_play = true;
    memset(&g.chart, 0, sizeof g.chart);
    g.chart.count = 2;
    g.chart.notes[0] = (Note){500000, 1790000, 200, 120, 0, 10, false, 0, 200000, 0};
    g.chart.notes[1] = (Note){2121000, 3411000, 200, 120, 0, 10, true, 0, 200000, 0};
    game_reset_play_state(&g);
    g.save.no_fail = 1;
    assert(judge(&g, 1790000, 4, 0, 4));
    assert(g.next == 1 && (g.held & 4u));
    memset(top_buf, 0, sizeof top_buf);
    draw(&g, PLAY, 1890000, top_buf, bot_buf, 4);
    unsigned nz = 0;
    for (unsigned i = 0; i < 400 * 240; i++)
      if (top_buf[i])
        nz++;
    assert(nz > 50u);
    art_close();
  }

  /* M30: Edit Mode chart helpers, binary round-trip & DP guard */
  {
    memset(&g.chart, 0, sizeof g.chart);
    int idx = 0;
    assert(chart_add_note(&g.chart, 2000000, 0, 100, 100, &idx));
    assert(g.chart.count == 1 && idx == 0);
    assert(chart_add_note(&g.chart, 1000000, 9, 250, 150, &idx));
    assert(g.chart.count == 3);
    assert(g.chart.notes[0].hit == 1000000 && g.chart.notes[0].kind == 9 &&
           !g.chart.notes[0].release);
    assert(g.chart.notes[1].hit == 1500000 && g.chart.notes[1].kind == 9 &&
           g.chart.notes[1].release);
    assert(g.chart.notes[2].hit == 2000000 && g.chart.notes[2].kind == 0);
    /* Convert hold -> normal removes paired release */
    idx = 0;
    assert(chart_set_note_kind(&g.chart, &idx, 4));
    assert(g.chart.count == 2 && g.chart.notes[0].kind == 4 &&
           !g.chart.notes[0].release);
    /* Convert normal -> hold adds paired release */
    assert(chart_set_note_kind(&g.chart, &idx, 10));
    assert(g.chart.count == 3 && g.chart.notes[1].release &&
           g.chart.notes[1].kind == 10);
    /* Save / exists / load / delete round-trip */
    assert(edit_chart_save("/tmp", 99, 1, &g.chart));
    assert(edit_chart_exists("/tmp", 99));
    Chart loaded = {0};
    assert(edit_chart_load("/tmp", 99, &loaded));
    assert(loaded.count == 3 && loaded.notes[0].kind == 10 &&
           loaded.notes[1].release);
    assert(edit_chart_delete("/tmp", 99));
    assert(!edit_chart_exists("/tmp", 99));
    /* Delete hold deletes both start and release */
    idx = 0;
    assert(chart_delete_note(&g.chart, &idx));
    assert(g.chart.count == 1 && g.chart.notes[0].kind == 0);
    /* Edit Mode transition flow & 0 DP award */
    g.popup_kind = POPUP_NONE;
    g.edit_sel = 0;
    assert(front_input(&g, EDIT, 2, false, false, false) == EDIT &&
           g.popup_kind == POPUP_EDIT_GO);
    assert(front_input(&g, EDIT, 2, false, false, false) == EDIT_SELECT);
    assert(front_input(&g, EDIT_SELECT, 2, false, false, false) == NOTES &&
           g.edit_active);
    assert(front_input(&g, NOTES, 0, true, false, false) == PV_START &&
           g.edit_return_mode == NOTES);
    uint32_t dp_before = g.save.total_dp;
    result_begin(&g, false);
    assert(g.earned_dp == 0 && g.save.total_dp == dp_before);
    g.edit_active = false;
  }

  /* M30: Chance Time final-note flush */
  {
    memset(&g.chart, 0, sizeof g.chart);
    g.chart.count = 1;
    g.chart.notes[0] = (Note){100000, 1000000, 200, 120, 0, 0, false, 0, 200000, 0};
    g.chart.event_count = 2;
    g.chart.events[0] = (PvEvent){500000, 1, EV_CHANCE};
    g.chart.events[1] = (PvEvent){1200000, 0, EV_CHANCE};
    game_reset_play_state(&g);
    g.prev_chance = true;
    assert(judge(&g, 1000000, 1, 0, 1));
    assert(g.chance_end_bonus == 50000u && g.chance_total == 0);
  }

  /* M31: edit_chart_load n==0 / n==1024 / corrupt bounds, nested holds, events,
   * POPUP_EDIT_SAVE_EXIT, CONFIRM back, watch_mode top clear */
  {
    Chart c0 = {0}, cl = {0};
    assert(edit_chart_save("/tmp", 98, 0, &c0));
    assert(edit_chart_load("/tmp", 98, &cl) && cl.count == 0);
    assert(edit_chart_delete("/tmp", 98));
    for (unsigned i = 0; i < 1024u; i++)
      c0.notes[i] = (Note){(int)(i * 1000u), (int)(i * 1000u + 500000u), 200,
                           120, 0, 0, false, 0, 200000, 0};
    c0.count = 1024u;
    assert(edit_chart_save("/tmp", 98, 0, &c0));
    assert(edit_chart_load("/tmp", 98, &cl) && cl.count == 1024u);
    assert(edit_chart_delete("/tmp", 98));
    /* Corrupt spawn < 0 rejected */
    c0.count = 1;
    c0.notes[0].spawn = -500;
    assert(edit_chart_save("/tmp", 98, 0, &c0));
    assert(!edit_chart_load("/tmp", 98, &cl));
    assert(edit_chart_delete("/tmp", 98));
    /* Corrupt hit > 600000000 rejected */
    c0.notes[0].spawn = 100;
    c0.notes[0].hit = 700000000;
    assert(edit_chart_save("/tmp", 98, 0, &c0));
    assert(!edit_chart_load("/tmp", 98, &cl));
    assert(edit_chart_delete("/tmp", 98));
    /* Nested hold pairing: Start1, Start2, Rel1, Rel2 */
    memset(&g.chart, 0, sizeof g.chart);
    g.chart.count = 4;
    g.chart.notes[0] = (Note){0, 1000000, 100, 100, 0, 8, false, 0, 200000, 0};
    g.chart.notes[1] = (Note){0, 1250000, 120, 100, 0, 8, false, 0, 200000, 0};
    g.chart.notes[2] = (Note){0, 1500000, 120, 100, 0, 8, true, 0, 200000, 0};
    g.chart.notes[3] = (Note){0, 1750000, 100, 100, 0, 8, true, 0, 200000, 0};
    int del_i = 0;
    assert(chart_delete_note(&g.chart, &del_i) && g.chart.count == 2);
    assert(g.chart.notes[0].hit == 1250000 && !g.chart.notes[0].release);
    assert(g.chart.notes[1].hit == 1500000 && g.chart.notes[1].release);
    /* chart_set_event insert + replace within 50ms */
    assert(chart_set_event(&g.chart, 2000000, EV_CAMERA, 2));
    assert(g.chart.event_count == 1 && g.chart.events[0].id == 2);
    assert(chart_set_event(&g.chart, 2020000, EV_CAMERA, 5));
    assert(g.chart.event_count == 1 && g.chart.events[0].id == 5);
    /* POPUP_EDIT_SAVE_EXIT Yes & No */
    g.popup_kind = POPUP_EDIT_SAVE_EXIT;
    g.edit_dirty = true;
    g.edit_active = true;
    g.edit_save_req = false;
    g.edit_exit_after_save = false;
    assert(front_input(&g, NOTES, 2, false, false, false) == NOTES &&
           g.edit_save_req && g.edit_exit_after_save && g.edit_dirty);
    g.popup_kind = POPUP_EDIT_SAVE_EXIT;
    g.edit_save_req = false;
    assert(front_input(&g, NOTES, 4, false, true, false) == EDIT_SELECT &&
           !g.edit_dirty && !g.edit_active && !g.edit_exit_after_save);
    /* CONFIRM back clears edit_active and watch_mode */
    g.edit_active = true;
    g.watch_mode = true;
    g.edit_return_mode = EDIT_SELECT;
    g.popup_kind = POPUP_NONE;
    assert(front_input(&g, CONFIRM, 4, false, true, false) == EDIT_SELECT &&
           !g.edit_active && !g.watch_mode);
    /* watch_mode clears top overlay buffer */
    static uint16_t top_w[400 * 240], bot_w[320 * 240];
    memset(top_w, 0xff, sizeof top_w);
    transparent_play = true;
    g.watch_mode = true;
    draw(&g, PLAY, 0, top_w, bot_w, 0);
    unsigned wnz = 0;
    for (unsigned i = 0; i < 400 * 240; i++)
      if (top_w[i])
        wnz++;
    assert(wnz == 0);
    g.watch_mode = false;
  }
}
