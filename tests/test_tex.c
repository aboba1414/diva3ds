#include <math.h>
#include "igb.h"
#include "probe.h"
#include "render/art.h"
#include "render/hud_pack.h"
#include "render/ui.h"
#include "tex.h"
#include <assert.h>
#include <string.h>
#include <zlib.h>
// Reference CRCs from Pillow's independent RGBA output on the local files.
static const struct {
  const char *name;
  uint32_t crc;
} reference[] = {
    {"rtmg_thum_01.png", 0x1add5f5c}, {"rtmg_thum_02.png", 0x32f7c87d},
    {"pv_sprite01.png", 0x22f59582},  {"load_00.png", 0x3e30cc73},
    {"pv_start_94.png", 0x52be10c3},  {"mtit_base_01.png", 0x8824aff8}};
static unsigned checksum(const Texture *t) {
  unsigned crc = 0;
  unsigned char row[512 * 4];
  for (unsigned y = 0; y < t->h; y++) {
    for (unsigned x = 0; x < t->w; x++) {
      uint32_t p = tex_get(t, x, y);
      for (unsigned j = 0; j < 4; j++)
        row[x * 4 + j] = p >> (24 - 8 * j);
    }
    crc = crc32(crc, row, t->w * 4);
  }
  return crc;
}
static uint16_t top[400 * 240], bottom[320 * 240];
static Game game;
static void test_pack(void) {
  static uint8_t ui[400 * 240], fx[400 * 240];
  static uint32_t tile[512 * 256];
  for (unsigned i = 0; i < 400 * 240; i++) {
    top[i] = (i % 193 == 0) ? (uint16_t)i : 0;
    ui[i] = (uint8_t)(i * 7u);
    fx[i] = i % 997 == 0 ? 120 : 0;
  }
  for (unsigned m = 0; m < 4; m++) {
    memset(tile, 0xff, sizeof tile);
    hud_pack(tile, top, m & 1 ? ui : NULL, m & 2 ? fx : NULL);
    for (unsigned x = 0; x < 400; x++)
      for (unsigned y = 0; y < 240; y++) {
        unsigned i = x * 240 + 239 - y, c = top[i],
                 a = (m & 1) ? ui[i] : (c ? 255 : 0);
        if ((m & 2) && fx[i])
          a = fx[i];
        unsigned expect = ((c & 0xf800u) << 16) | ((c & 0x7e0u) << 13) |
                          ((c & 31u) << 11) | a;
        assert(tile[tex_offset(512, x, y)] == expect);
      }
    assert(tile[tex_offset(512, 400, 0)] == UINT32_MAX);
  }
  memset(top, 0, sizeof top);
}
int main(int argc, char **argv) {
  test_pack();
  assert(argc == 2 || (argc == 3 && !strcmp(argv[2], "--crc")));
  assert(tex_offset(16, 7, 7) == 63 && tex_offset(16, 8, 0) == 64 &&
         tex_offset(16, 0, 8) == 128 && tex_offset(16, 3, 4) == 37);
  Cpk c;
  assert(open_archive(&c, argv[1], 3));
  static EntryTrack track[ENTRY_TRACKS];
  assert(igb_entry_tracks(&c,track));
  assert(track[0].n==3 && track[0].key[2].angle[0]<-1079.f);
  assert(track[43].key[2].scale[0]>12.f && track[75].key[3].pos[0]<-5.99f);
  unsigned count = 0, matched = 0;
  Texture t = {0};
  assert(!tex_open(&t, &c, "pv_start_67.txt") && !t.pixels);
  for (unsigned i = 0; i < c.count; i++) {
    const char *name = c.items[i].name;
    if (!strstr(name, ".png"))
      continue;
    assert(tex_open(&t, &c, name));
    count++;
    if (argc == 3)
      printf("%s %08x\n", name, checksum(&t));
    assert(t.w <= t.pw && t.h <= t.ph && !(t.pw & (t.pw - 1)) &&
           !(t.ph & (t.ph - 1)));
    if (t.w < t.pw)
      assert(tex_get(&t, t.w, 0) == 0);
    for (unsigned j = 0; j < sizeof reference / sizeof *reference; j++)
      if (!strcmp(reference[j].name, name)) {
        assert(checksum(&t) == reference[j].crc);
        matched++;
      }
    tex_free(&t);
  }
  cpk_close(&c);
  assert(count == 199 && matched == 6);
  assert(catalog(&game, argv[1]) && game.songs == 37 && art_init(argv[1]));
  for (unsigned i=0;i<4;i++) assert(art_entry_layer(i)->pixels);
  assert(entry_sample(0,.75f).angle[0]<-530 && entry_sample(0,1.5f).angle[0]<-1079);
  assert(fabsf(entry_sample(45,.1f).scale[0])<.0001f && entry_sample(45,.3f).scale[0]>1);
  assert(entry_sample(43,1.3f).scale[0]>entry_sample(43,.7f).scale[0]);
  // A translucent sprite edge must never punch a hole in the opaque HUD.
  extern uint8_t hit_alpha[400 * 240];
  static uint16_t base_hud[400 * 240];
  static uint8_t base_alpha[400*240];
  unsigned holes = 0, changed = 0;
  transparent_play = true;
  // Drop through the danger threshold and recover without losing either bar.
  game.life = 64;
  art_hud_t(base_hud, &game, 0);
  game.life = 63;
  art_hud_t(top, &game, 0);
  unsigned accents=0;
  for (int x=0; x<400; ++x) for (int y=0; y<240; ++y) {
    int i=x*240+239-y;
    if (y<18 || (y>=223 && x>=60)) {
      if (base_hud[i]) assert(top[i]);
      accents += base_hud[i]!=top[i];
    }
  }
  assert(accents>0);
  game.life = 64;
  art_hud_t(top, &game, 0);
  assert(!memcmp(top,base_hud,sizeof top));
  for (int warn = 0; warn < 2; warn++) {
    game.life = warn ? 12 : 180;
    art_hud_t(base_hud, &game, 0);
    memcpy(base_alpha,hit_alpha,sizeof base_alpha);
    unsigned top_a=base_alpha[180*240+239-6], bot_a=base_alpha[210*240+239-232];
    fprintf(stderr,"warning=%d bar alpha %u %u\n",warn,top_a,bot_a);
    assert(top_a>16 && top_a<255 && bot_a>16 && bot_a<255);
    for (int y = 0; y < 240; y += 3) {
      art_hud_t(top, &game, 0);
      art_note_fly(top, 260, y, 5, (y & 1) != 0);
      art_judge_combo(top, 1, 22, 80, y);
      art_burst(top, y%2 ? 5 : 394, y, 120000);
      art_burst(top, 200, y, 60000);
      for (int i = 0; i < 400 * 240; i++) {
        if (!base_alpha[i] || (base_hud[i]==top[i] && hit_alpha[i]==base_alpha[i]))
          continue;
        changed++;
        holes += hit_alpha[i] < base_alpha[i];
      }
    }
    art_hud_t(top, &game, 0);
    assert(!memcmp(top, base_hud, sizeof top));
    for (int i = 0; i < 400 * 240; i++)
      assert(hit_alpha[i]==base_alpha[i]);
  }
  art_burst(top,200,120,450000);
  art_judge_timed(top,1,2,200,120,650000);
  assert(!memcmp(top,base_hud,sizeof top));
  art_judge_timed(top,1,2,200,120,500000);
  assert(memcmp(top,base_hud,sizeof top));
  art_hud_t(top,&game,0);
  assert(!memcmp(top,base_hud,sizeof top));
  // Extreme positions must never overwrite the title, score or lyric strip.
  for (int grade=0;grade<5;grade++) for(int x=0;x<=400;x+=40) {
    art_hud_t(top,&game,0);
    art_judge_combo(top,grade,9999,x,-40);
    art_judge_combo(top,grade,9999,x,255);
    for(int col=0;col<400;col++) for(int row=0;row<240;row++) {
      if(row>=21 && row<(col<54 ? 187 : 218)) continue;
      int idx=col*240+239-row;
      assert(top[idx]==base_hud[idx]);
    }
  }
  transparent_play = false;
  fprintf(stderr, "HUD overlaps=%u holes=%u\n", changed, holes);
  assert(changed > 0 && !holes);
  for (int kind = 4; kind < 8; kind++) {
    memset(top, 0, sizeof top);
    art_target_fx(top, 200, 120, kind, 0.37f, false);
    unsigned ink = 0;
    for (int x = -13; x <= 13; x++)
      for (int y = -13; y <= 13; y++) {
        uint16_t pixel = top[(200 + x) * 240 + 119 - y];
        if (x * x + y * y > 280)
          assert(!pixel);
        ink += pixel != 0;
      }
    assert(ink > 110 && ink < 480);
  }
  // A PSP clock hand must extend beyond the target at each quarter turn.
  for (int f=0;f<4;f++) {
    static const int dx[]={0,-1,0,1},dy[]={-1,0,1,0};
    memset(top,0,sizeof top);
    art_note_target(top,200,120,1,1,true);
    assert(!top[200*240+119+13]);
    art_target_fx(top,200,120,1,f*.25f,true);
    assert(top[(200+15*dx[f])*240+119-15*dy[f]]);
  }
  game.has_save = false;
  game.title_menu = false;
  game.title_sel = 0;
  assert(front_input(&game, TITLE, 0, true, false, false) == TITLE &&
         game.title_menu);
  draw(&game, TITLE, 0, top, bottom, 0);
  for(int x=0;x<160;x++) for(int y=132;y<=229;y++) {
    unsigned left=ui_touch(TITLE,x,y),right=ui_touch(TITLE,319-x,y);
    assert((left==0 && right==0) || (left==16 && right==2) || (left==64 && right==4));
  }
  for(int sel=0;sel<3;sel++){
    game.title_sel=sel;
    game.save.lang=0;
    draw(&game,TITLE,0,top,bottom,0);
    memcpy(base_hud,top,sizeof top);
    game.save.lang=1;
    draw(&game,TITLE,0,top,bottom,0);
    assert(!memcmp(base_hud,top,sizeof top));
  }
  game.save.lang=game.title_sel=0;
  assert(ui_touch(TITLE,255,155)==2 && ui_touch(TITLE,180,205)==4);
  assert(front_input(&game,TITLE,ui_touch(TITLE,55,205),0,0,0)==TITLE && game.title_sel==1);
  assert(front_input(&game,TITLE,ui_touch(TITLE,55,155),0,0,0)==TITLE && game.title_sel==0);
  assert(front_input(&game,TITLE,ui_touch(TITLE,180,205),0,0,0)==TITLE && !game.title_menu);
  draw(&game,TITLE,0,top,bottom,0);
  assert(ui_touch(TITLE,55,133)==0);
  assert(front_input(&game,TITLE,ui_touch(TITLE,160,173),0,0,0)==TITLE && game.title_menu);
  /* Fix 1: NEW GAME ALWAYS opens ONBOARD even if has_save is true */
  assert(front_input(&game, TITLE, 0, true, false, false) == ONBOARD &&
         game.onboard_step == 0);
  game.has_save = true;
  game.title_menu = false;
  game.title_sel = 0;
  assert(front_input(&game, TITLE, 0, true, false, false) == TITLE &&
         game.title_menu);
  assert(front_input(&game, TITLE, 0, true, false, false) == ONBOARD &&
         game.onboard_step == 0);
  game.title_sel = 1;
  assert(front_input(&game, TITLE, 0, true, false, false) == ONBOARD && game.picker==2);
  int prev_slot=game.cursor;
  assert(front_input(&game, ONBOARD, 64, false, false, false)==ONBOARD &&
         game.cursor==(prev_slot+1)%3);
  assert(front_input(&game, ONBOARD, 4, false, false, false)==TITLE && !game.picker);
  assert(front_input(&game, HOME, 2, false, false, false) == RHYTHM);
  assert(front_input(&game, RHYTHM, 2, false, false, false) == MENU);
  assert(front_input(&game, MENU, 2, false, false, false) == MENU_DIFF);
  assert(front_input(&game, MENU_DIFF, 2, false, false, false) == CONFIRM);
  assert(front_input(&game, CONFIRM, 4, false, false, false) == MENU_DIFF);
  assert(front_input(&game, MENU_DIFF, 4, false, false, false) == MENU);
  assert(front_input(&game, MENU, 2, false, false, false) == MENU_DIFF);
  assert(front_input(&game, MENU_DIFF, 2, false, false, false) == CONFIRM);
  assert(front_input(&game, CONFIRM, 2, false, false, false) == PREPARE);
  assert(front_input(&game, PV_START, 4, false, false, false) == MENU_DIFF);
  assert(front_input(&game, MENU_DIFF, 2, false, false, false) == CONFIRM);
  assert(front_input(&game, CONFIRM, 2, false, false, false) == PREPARE);
  assert(front_input(&game, PV_START, 2, false, false, false) == LOADING);
  assert(front_input(&game, MENU, 4, false, false, false) == RHYTHM);
  assert(front_input(&game, RHYTHM, 4, false, false, false) == HOME);
  assert(front_input(&game, HOME, 64, false, false, false) == HOME);
  assert(front_input(&game, HOME, 2, false, false, false) == MODULE);
  assert(front_input(&game, MODULE, 2, false, false, false) == MODULE_LIST);
  assert(front_input(&game, MODULE_LIST, 4, false, false, false) == MODULE);
  assert(front_input(&game, MODULE, 4, false, false, false) == HOME);
  game.option_sel = 7; /* OFFSET */
  assert(front_input(&game, OPTIONS, 32, false, false, false) == OPTIONS &&
         game.save.audio_offset_ms == 5);
  assert(front_input(&game, OPTIONS, 64, false, false, false) == OPTIONS &&
         game.option_sel == 8);
  assert(front_input(&game, OPTIONS, 2, false, false, false) == OPTIONS &&
         game.save.no_fail);
  assert(front_input(&game, OPTIONS, 64, false, false, false) == OPTIONS &&
         game.option_sel == 9);
  assert(front_input(&game, OPTIONS, 2, false, false, false) == OPTIONS &&
         game.save.lang == 1);
  game.option_sel = 3; /* AUTOSAVE */
  game.save.autosave = 1;
  assert(front_input(&game, OPTIONS, 2, false, false, false) == OPTIONS &&
         game.save.autosave == 0);
  game.save.lang = 0;
  game.save.autosave = 1;
  extern bool ui_alpha_mode;
  extern uint8_t ui_alpha[400*240];
  ui_alpha_mode=true;
  {
    static uint32_t full[512*256], partial_hud[512*256];
    int menus[]={HOME,MENU,MENU_DIFF};
    for (unsigned i=0;i<3;i++) for(int lang=0;lang<2;lang++) {
      game.save.lang=lang;
      memset(top,0,sizeof top);
      memset(ui_alpha,0,sizeof ui_alpha);
      art_front(top,&game,menus[i],100);
      hud_pack(partial_hud,top,ui_alpha,NULL);
      art_refresh_controls(top,&game,menus[i],1278);
      hud_pack_from(224,partial_hud,top,ui_alpha,NULL);
      memset(top,0,sizeof top);
      memset(ui_alpha,0,sizeof ui_alpha);
      art_front(top,&game,menus[i],1278);
      hud_pack(full,top,ui_alpha,NULL);
      assert(!memcmp(full,partial_hud,sizeof full));
    }
    puts("HOME + MENU + MENU_DIFF controls match full HUD in both languages PASS");
  }
  for(int lang=0;lang<2;lang++) for(int sel=0;sel<11;sel++) {
    game.option_sel=sel;
    game.save.lang=lang;
    memset(ui_alpha,255,sizeof ui_alpha);
    art_front(top,&game,OPTIONS,0);
    for(int i=0;i<400*240;i++) assert(ui_alpha[i]==255);
  }
  ui_alpha_mode=false;
  game.save.lang=0;
  {
    game.popup_kind = POPUP_ROOM_ENTER;
    assert(front_input(&game,ROOM,2,0,0,0)==ROOM_INSIDE && game.room_view_only);
    assert(front_input(&game,ROOM_INSIDE,1,0,0,0)==ROOM_INSIDE && !game.room_view_only);
    game.room_menu_sel = 2;
    int tracks[37];
    assert(room_songs(&game,tracks)>=2);
    unsigned input[] = {2,2,2,2,512,128,2,2,4,4,64,64,2,2,64,2,4,16,2,8};
    for (unsigned i=0;i<sizeof input/sizeof *input;i++) {
      assert(front_input(&game,ROOM_INSIDE,input[i],0,0,0)==ROOM_INSIDE);
      if (i==0) assert(game.popup_kind==POPUP_MUSIC_ENTER);
      if (i==1) assert(game.room_sub==MUSIC_MENU);
      if (i==2) assert(game.room_sub==MUSIC_LIST);
      if (i==3) assert(game.room_play && game.room_track==tracks[0]);
      if (i==4) assert(game.room_track==tracks[1]);
      if (i==6) assert(game.room_paused);
      if (i==7) assert(!game.room_paused);
      if (i==18) {
        assert(game.room_queue && game.queue_count==2);
        room_finished(&game,false);
        assert(game.room_track==tracks[1]);
      }
      draw(&game,ROOM_INSIDE,0,top,bottom,0);
    }
    assert(!game.room_play);
    game.room_menu_sel=game.room_sub=game.room_juke_sel=game.room_track=0;
    game.room_queue=false;
    game.queue_count=0;
    room_clock(&game,10000,1439,0);
    for(int kind=5;kind<=7;kind++){
      game.room_menu_sel=kind;
      game.room_view_only=false;
      game.room_sub=0;
      for(int j=0;j<2;j++)assert(front_input(&game,ROOM_INSIDE,2,0,0,0)==ROOM_INSIDE);
      assert(game.room_sub==TIMER_SETUP);
      draw(&game,ROOM_INSIDE,0,top,bottom,0);
      assert(front_input(&game,ROOM_INSIDE,2,0,0,0)==ROOM_INSIDE);
      if(kind==7) {
        assert(game.room_sub==WAKE_LIST);
        assert(front_input(&game,ROOM_INSIDE,2,0,0,0)==ROOM_INSIDE);
      }
    }
    assert(game.room_sleep_at==10300 && game.room_alarm_at==10300);
    room_clock(&game,10000,1439,0);
    assert(game.room_wake_at==10060);
    room_clock(&game,10060,0,0);
    assert(game.room_play && game.timer_ring && game.pv[game.room_track]==97);
    game.timer_ring=game.room_play=false;
    game.room_alarm_at++;
    room_clock(&game,10300,4,0);
    assert(game.room_asleep);
    room_clock(&game,10301,4,1);
    assert(!game.room_asleep && game.timer_ring);
    game.timer_ring=game.timer_save=game.room_view_only=false;
    game.room_menu_sel=game.save.sleep_minutes=game.save.wake_minute_plus_one=game.save.wake_song=0;
    puts("Sleep / navigate / midnight wake PASS");
  }
  game.option_sel = 0;
  for (int mode = TITLE; mode <= RECORDS_SUB; mode++)
    draw(&game, mode, 0, top, bottom, 0);
  game.shop_stage = 1;
  for (int cat = 0; cat < 4; cat++) {
    game.shop_cat = cat;
    game.shop_tab = 0;
    game.shop_sel = 0;
    draw(&game, SHOP, 0, top, bottom, 0);
  }
  game.shop_stage = 0;
  for (int lang = 0; lang <= 1; lang++) for (int st = 0; st <= 10; st++) {
    game.save.lang = lang;
    game.onboard_step = st;
    draw(&game, ONBOARD, 0, top, bottom, 0);
  }
  game.onboard_step = 0;
  for (game.sel = 0; game.sel < game.songs; game.sel++) {
    int pv = game.pv[game.sel];
    assert(art_select(pv) && art_prepare(pv));
    draw(&game, MENU, 0, top, bottom, 0);
    draw(&game, MENU_DIFF, 0, top, bottom, 0);
    draw(&game, CONFIRM, 0, top, bottom, 0);
    draw(&game, PREPARE, 0, top, bottom, 0);
    draw(&game, LOADING, 0, top, bottom, 0);
    for (int k = 0; k < 5; k++) {
      game.last = k;
      draw(&game, PLAY, 0, top, bottom, 0);
    }
    draw(&game, RESULT, 0, top, bottom, 0);
  }
  game.sel = 0;
  for (int item = 0; item < HOME_COUNT; item++) {
    game.home_sel = item;
    draw(&game, HOME, 0, top, bottom, 0);
  }
  game.home_sel = 0;
  static uint16_t before[320 * 240];
  draw(&game, HOME, 0, top, bottom, 0);
  memcpy(before, bottom, sizeof before);
  draw(&game, DEMO, 0, top, bottom, 0);
  draw(&game, HOME, 0, top, bottom, 0);
  assert(!memcmp(before, bottom, sizeof before));
  // Do not wait for a 250 ms cache tick when a new action becomes available.
  game.result_phase1_ms=3001;
  game.result_skip=false;
  game.result_ms=5750;
  draw(&game,RESULT,0,top,bottom,0);
  const unsigned transitions[]={5751,7051,8051};
  for(int i=0;i<3;i++){
    memcpy(before,bottom,sizeof before);
    game.result_ms=transitions[i];
    draw(&game,RESULT,0,top,bottom,0);
    assert(memcmp(before,bottom,sizeof before));
  }
  game.sel = 0;
  for (unsigned keys=0;keys<=15;keys+=15) {
    game.save.psp_notes=0;
    draw(&game,PLAY,0,top,bottom,keys);
    memcpy(before,bottom,sizeof before);
    game.save.psp_notes=1;
    draw(&game,PLAY,0,top,bottom,keys);
    const int cx[]={160,248,160,72},cy[]={62,120,178,120};
    for(int k=0;k<4;k++){
      unsigned changed_px=0;
      for(int x=cx[k]-16;x<=cx[k]+16;x++)
        for(int y=cy[k]-16;y<=cy[k]+16;y++){
          int idx=x*240+239-y;
          changed_px+=bottom[idx]!=before[idx];
        }
      assert(changed_px>50);
    }
    game.save.psp_notes=0;
    draw(&game,PLAY,0,top,bottom,keys);
    assert(!memcmp(before,bottom,sizeof before));
  }
  for(int kind=4;kind<8;kind++){
    memset(top,0,sizeof top);
    art_target_fx(top,200,120,kind,0,true);
    int pixels=0;
    for(int i=0;i<400*240;i++) pixels+=top[i]!=0;
    assert(pixels>180 && pixels<490);
  }
  for (int style = 0; style < 2; style++)
  for (int kind = 0; kind < 12; kind++) {
    memset(top, 0, sizeof top);
    art_note_fly(top, 200, 120, kind, style);
    int pixels = 0;
    for (int j = 0; j < 400 * 240; j++)
      pixels += top[j] != 0;
    assert(pixels > 30 && pixels <= 28 * 28);
  }
  game.edit_sub=2;
  game.edit_cursor_us=1500000;
  game.note_index=0;
  game.chart.count=1;
  for(int kind=0;kind<12;kind++) {
    game.chart.notes[0]=(Note){.kind=kind,.hit=1500000,.x=200,.y=120};
    game.save.psp_notes=0;
    draw(&game,NOTES,0,top,bottom,0);
    memcpy(base_hud,top,sizeof top);
    memcpy(before,bottom,sizeof before);
    game.save.psp_notes=1;
    draw(&game,NOTES,0,top,bottom,0);
    int stage=0,lane=0;
    for(int x=190;x<210;x++) for(int y=-10;y<10;y++){
      int idx=x*240+239-y;
      stage+=top[idx-79]!=base_hud[idx-79];
      lane+=top[idx-165]!=base_hud[idx-165];
    }
    assert(stage>12 && lane>12 && memcmp(bottom,before,sizeof before));
    game.save.psp_notes=0;
    draw(&game,NOTES,0,top,bottom,0);
    assert(!memcmp(base_hud,top,sizeof top) && !memcmp(before,bottom,sizeof before));
    assert(game.chart.notes[0].kind==kind);
  }
  art_close();
  printf("PNG %u CRC %u menu %d PASS\n", count, matched, game.songs);
}
