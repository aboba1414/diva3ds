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
  // A translucent sprite edge must never punch a hole in the opaque HUD.
  extern uint8_t hit_alpha[400 * 240];
  static uint16_t base_hud[400 * 240];
  unsigned holes = 0, changed = 0;
  transparent_play = true;
  for (int warn = 0; warn < 2; warn++) {
    game.life = warn ? 12 : 180;
    art_hud_t(base_hud, &game, 0);
    for (int y = 0; y < 240; y += 3) {
      art_hud_t(top, &game, 0);
      art_note_fly(top, 260, y, 5);
      art_judge_combo(top, 1, 22, 80, y);
      for (int i = 0; i < 400 * 240; i++) {
        if (!base_hud[i] || !hit_alpha[i])
          continue;
        changed++;
        holes += hit_alpha[i] != 255;
      }
    }
    art_hud_t(top, &game, 0);
    assert(!memcmp(top, base_hud, sizeof top));
    for (int i = 0; i < 400 * 240; i++)
      assert(!hit_alpha[i]);
  }
  transparent_play = false;
  fprintf(stderr, "HUD overlaps=%u holes=%u\n", changed, holes);
  assert(changed > 0 && !holes);
  for (int kind = 4; kind < 8; kind++) {
    memset(top, 0, sizeof top);
    art_target_fx(top, 200, 120, kind, 0.37f);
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
  game.has_save = false;
  game.title_menu = false;
  game.title_sel = 0;
  assert(front_input(&game, TITLE, 0, true, false, false) == TITLE &&
         game.title_menu);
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
  game.sel = 0;
  for (int kind = 4; kind < 8; kind++) {
    memset(top, 0, sizeof top);
    art_note_fly(top, 200, 120, kind);
    int pixels = 0;
    for (int j = 0; j < 400 * 240; j++)
      pixels += top[j] != 0;
    assert(pixels > 30 && pixels <= 28 * 28);
  }
  art_close();
  printf("PNG %u CRC %u menu %d PASS\n", count, matched, game.songs);
}
