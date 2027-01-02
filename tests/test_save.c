#include "audio/audio_engine.h"
#include "formats/dsc.h"
#include "formats/igb.h"
#include "game/game.h"
#include "game/save.h"
#include "probe.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t test_crc32(const void *data, size_t n) {
  const uint8_t *p = (const uint8_t *)data;
  uint32_t c = 0xffffffffu;
  for (size_t i = 0; i < n; i++) {
    c ^= p[i];
    for (int k = 0; k < 8; k++)
      c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
  }
  return ~c;
}
int main(int argc, char **argv) {
  assert(argc == 2);
  const char *root = argv[1];
  const char *path = "/tmp/diva3ds_test_save.bin";
  remove(path);

  /* 1. Save round-trip, corruption rejection, high-score tracking */
  SaveData s;
  assert(!save_load(&s, path));
  assert(s.magic == SAVE_MAGIC && s.version == SAVE_VERSION &&
         SAVE_VERSION == 5u && s.autosave == 1u && s.pv_bgm_vol == 70u &&
         s.sys_bgm_vol == 70u && s.se_vol == 70u && s.install_data == 0u);
  assert(save_update(&s, 5, 3, 125000, 120, 9650, 4));
  assert(!save_update(&s, 5, 3, 99000, 80, 9100, 3));
  s.audio_offset_ms = 200;
  s.no_fail = 1;
  assert(s.psp_notes == 1u);
  s.total_dp = 1234567;
  s.sleep_minutes=35; s.wake_song=36; s.wake_minute_plus_one=1440;
  s.lang = 5;
  s.autosave = 7;
  s.pv_bgm_vol = 83;
  s.help_stock[0] = 12;
  assert(save_store(&s, path));

  SaveData r;
  const char *backup="/tmp/diva3ds_test_save.bin.bak";
  assert(rename(path,backup)==0);
  assert(save_load(&r,path) && r.total_dp==1234567 && r.psp_notes == 1);
  assert(rename(backup,path)==0);
  assert(save_load(&r, path));
  assert(r.total_dp == 1234567);
  assert(r.sleep_minutes==35 && r.wake_song==36 && r.wake_minute_plus_one==1440);
  assert(r.slots[5][3].score == 125000 && r.slots[5][3].plays == 2);
  assert(r.audio_offset_ms == 150 && r.no_fail == 1 && r.lang == 1 &&
         r.autosave == 1 && r.pv_bgm_vol == 80 && r.help_stock[0] == 9);
  r.autosave = 0;
  r.psp_notes = 0;
  assert(save_store(&r, path));
  assert(save_load(&r, path) && r.autosave == 0);
  assert(r.psp_notes == 0u);
  r.psp_notes = 255;
  save_clamp_settings(&r);
  assert(r.psp_notes == 1u);
  r.audio_offset_ms = -200;
  save_clamp_settings(&r);
  assert(r.audio_offset_ms == -150);

  /* 1b. V2 -> V5, V3 -> V5, and V4 -> V5 migrations */
  {
    const size_t off_v2_crc = offsetof(SaveData, autosave);
    const size_t off_v3_dp = offsetof(SaveData, autosave);
    const size_t off_v3_crc = offsetof(SaveData, total_dp);
    const size_t off_v4_dp = offsetof(SaveData, total_dp);
    const size_t off_v4_crc = offsetof(SaveData, pv_bgm_vol);
    uint8_t raw[sizeof(SaveData)];
    memset(raw, 0, sizeof raw);
    SaveData base;
    save_init(&base);
    base.version = 2u;
    base.slots[2][1] = (SaveSlot){.score = 77777, .rank = 3, .plays = 1};
    memcpy(raw, &base, off_v2_crc);
    uint32_t c2 = test_crc32(raw, off_v2_crc);
    memcpy(raw + off_v2_crc, &c2, 4u);
    FILE *mf = fopen(path, "wb");
    assert(mf && fwrite(raw, 1, off_v2_crc + 4u, mf) == off_v2_crc + 4u);
    fclose(mf);
    assert(save_load(&r, path));
    assert(r.version == 5u && r.autosave == 1u && r.total_dp == 0u &&
           r.pv_bgm_vol == 70u && r.slots[2][1].score == 77777);

    memset(raw, 0, sizeof raw);
    base.version = 3u;
    base.lang = 1u;
    memcpy(raw, &base, off_v3_dp);
    uint32_t dp3 = 42000u;
    memcpy(raw + off_v3_dp, &dp3, 4u);
    uint32_t c3 = test_crc32(raw, off_v3_crc);
    memcpy(raw + off_v3_crc, &c3, 4u);
    mf = fopen(path, "wb");
    assert(mf && fwrite(raw, 1, off_v3_crc + 4u, mf) == off_v3_crc + 4u);
    fclose(mf);
    assert(save_load(&r, path));
    assert(r.version == 5u && r.autosave == 1u && r.total_dp == 42000u &&
           r.cumulative_dp == 42000u && r.lang == 1u &&
           r.slots[2][1].score == 77777);

    memset(raw, 0, sizeof raw);
    base.version = 4u;
    base.autosave = 0u;
    base.lang = 1u;
    memcpy(raw, &base, off_v4_dp);
    uint32_t dp4 = 99000u;
    memcpy(raw + off_v4_dp, &dp4, 4u);
    uint32_t c4 = test_crc32(raw, off_v4_crc);
    memcpy(raw + off_v4_crc, &c4, 4u);
    mf = fopen(path, "wb");
    assert(mf && fwrite(raw, 1, off_v4_crc + 4u, mf) == off_v4_crc + 4u);
    fclose(mf);
    assert(save_load(&r, path));
    assert(r.version == 5u && r.autosave == 0u && r.total_dp == 99000u &&
           r.cumulative_dp == 99000u && r.lang == 1u &&
           r.room_owned == 1u && r.slots[2][1].score == 77777);
  }

  /* Corrupt one byte and verify rejection */
  FILE *f = fopen(path, "r+b");
  assert(f);
  fseek(f, 20, SEEK_SET);
  fputc(0xff, f);
  fclose(f);
  assert(!save_load(&r, path));
  assert(r.slots[5][3].score == 0 && r.slots[5][3].plays == 0);
  remove(path);

  /* 2. DSC PV event timeline on pv_67_extreme.dsc */
  static int32_t buf[32768];
  Cpk c = {0};
  assert(open_archive(&c, root, 1));
  const CpkEntry *e = cpk_find(&c, "pv_67_extreme.dsc");
  assert(e && cpk_extract(&c, e, buf, sizeof buf, NULL, 0));
  static Chart ch;
  assert(dsc_parse(&ch, buf, e->size / 4));
  cpk_close(&c);
  assert(ch.duration > 10000000 && ch.event_count >= 100);
  PvState st0, st_mid, st_end;
  dsc_state_at(&ch, 0, &st0);
  dsc_state_at(&ch, ch.duration / 2, &st_mid);
  dsc_state_at(&ch, ch.duration, &st_end);
  assert(st_mid.camera != st0.camera || st_mid.motion != st0.motion);
  assert(st_mid.lyric > 0 && st_mid.progress >= 49 && st_mid.progress <= 51);
  assert(st_end.progress == 100);
  bool saw_chance = false, saw_chance_off = false;
  for (unsigned i = 0; i < ch.event_count; i++)
    if (ch.events[i].kind == EV_CHANCE) {
      if (ch.events[i].id)
        saw_chance = true;
      else
        saw_chance_off = true;
    }
  assert(saw_chance && saw_chance_off);

  /* 3. Per-PV costume loading + fallback */
  Scene *sc = calloc(1, sizeof *sc);
  assert(sc);
  assert(scene_load_pv(sc, root, 67));
  unsigned pv67_nv = sc->nv;
  assert(pv67_nv > sc->stage_vertices && sc->nb == 34);
  scene_free(sc);
  assert(scene_load_pv(sc, root, 999)); /* missing -> fallback to 000 */
  unsigned fb_nv = sc->nv;
  assert(fb_nv == 9028 && sc->nb == 34);
  scene_free(sc);
  free(sc);

  /* 4. Clear rate & rank + module catalog */
  Game *g = calloc(1, sizeof *g);
  assert(g);
  assert(catalog(g, root));
  assert(g->songs == 37 && g->module_count == 167);
  sc = calloc(1, sizeof *sc);
  assert(sc && scene_load_pv_mod(sc, root, 67, "skin01_000"));
  assert(sc->nv > sc->stage_vertices && sc->body_bones > 0);
  scene_free(sc);
  free(sc);
  g->chart.count = 100;
  g->grades[0] = 90;
  g->grades[1] = 10;
  assert(clear_rate_x100(g) == 10000 && clear_rank(g) == 5);
  g->grades[1] = 9;
  g->grades[2] = 1;
  assert(clear_rate_x100(g) == 9900 && clear_rank(g) == 4);
  assert(song_stars(3, 3) == 10 && song_stars(0, 1) == 4);
  assert(calc_earned_dp(0, 0, 0) == 110);
  /* 4-star exact integer DP (no float32 truncation) */
  assert(calc_earned_dp(0, 1, 1) == 390);
  assert(calc_earned_dp(0, 1, 2) == 3900);
  assert(calc_earned_dp(0, 1, 3) == 6500);
  assert(calc_earned_dp(0, 1, 4) == 9100);
  assert(calc_earned_dp(0, 1, 5) == 11700);

  /* 5. Real fail (life -> 0), offset helper, & system SFX + preview */
  assert(adjust_options(g, true, false, true));
  assert(g->save.audio_offset_ms == 5 && g->save.no_fail == 1);
  assert(game_effective_time(g, 100000) == 105000);
  g->save.no_fail = 0;
  assert(load_chart(g, root));
  assert(g->life == 127);
  judge(g, 1500000000, 0, 0, 0);
  assert(g->life == 0);

  Audio *au = calloc(1, sizeof *au);
  assert(au);
  assert(audio_load_sfx(au, root));
  for (int i = 0; i < SFX_COUNT; i++)
    assert(au->sfx[i].pcm != NULL && au->sfx[i].frames > 0);
  char vname[32];
  assert(audio_load_result_voice(au, root, 0, 0, 0, vname, sizeof vname));
  assert(au->voice.pcm != NULL && au->voice.frames > 0);
  assert(audio_load_hit_se(au, root, 1) && au->hit_frames > 0);
  assert(audio_load_hit_se(au, root, 0) && au->hit_frames == 0);
  assert(audio_preview(au, root, 67));
  assert(au->music.rate == RATE && au->music.frames > 0);
  cpk_close(&au->sound);
  audio_free_sfx(au);
  free(au);
  free(g);

  printf("save+dsc_pv+pv67_skin+sfx+fail PASS (events=%u dur=%ds pv67_nv=%u "
         "fb_nv=%u)\n",
         ch.event_count, ch.duration / 1000000, pv67_nv, fb_nv);
  return 0;
}
