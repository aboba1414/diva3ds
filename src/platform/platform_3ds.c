#include <math.h>
#include "audio/audio_engine.h"
#include "probe.h"
#include "igb.h"
#include "game/shop_data.h"
#include "render/art.h"
#include "render/render_3d.h"
#include "video/movie.h"
#include <3ds.h>
u32 __stacksize__ = 128 * 1024;
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static Audio audio;
static atomic_uint played, und, partial;
static atomic_bool stop, done, error, paused;
static ndspWaveBuf q[DEPTH], hit;
static int16_t *pcm;
static void channel(int id) {
  ndspChnReset(id);
  ndspChnSetRate(id, RATE);
  ndspChnSetFormat(id, NDSP_FORMAT_STEREO_PCM16);
  ndspChnSetInterp(id, NDSP_INTERP_POLYPHASE);
  float mix[12] = {1, 1};
  ndspChnSetMix(id, mix);
}
static void worker(void *unused) {
  (void)unused;
  unsigned head = 0, count = 0, base = 0;
  Adx *s = &audio.music;
  ndspChnSetPaused(0, true);
  bool priming = true, was_paused = false;
  while (!stop) {
    if (paused) {
      if (!was_paused) {
        ndspChnSetPaused(0, true);
        was_paused = true;
      }
      svcSleepThread(5000000);
      continue;
    }
    if (was_paused) {
      if (!priming)
        ndspChnSetPaused(0, false);
      was_paused = false;
    }
    while (count && q[head].status == NDSP_WBUF_DONE) {
      base += q[head].nsamples;
      head = (head + 1) % DEPTH;
      count--;
    }
    unsigned now = base;
    if (count) {
      ndspWaveBuf *b = &q[head];
      unsigned seq = ndspChnGetWaveBufSeq(0);
      unsigned pos = ndspChnGetSamplePos(0);
      if (seq == b->sequence_id && seq == ndspChnGetWaveBufSeq(0) &&
          pos < b->nsamples && b->status == NDSP_WBUF_PLAYING) {
        now += pos;
        if (pos && now > played)
          partial++;
      }
    }
    if (now > played)
      played = now;
    if (!count && !audio.preview_mode && s->position == s->frames) {
      done = true;
      return;
    }
    while (!stop && count < DEPTH &&
           (audio.preview_mode || s->position < s->frames)) {
      unsigned i = (head + count) % DEPTH;
      ndspWaveBuf *b = &q[i];
      int16_t *dst = pcm + i * BLOCK * 2;
      unsigned n = audio_pull(&audio, dst);
      if (!n || s->failed) {
        error = true;
        return;
      }
      DSP_FlushDataCache(dst, 4 * n);
      if (!priming &&
          (!count || q[(i + DEPTH - 1) % DEPTH].status == NDSP_WBUF_DONE))
        und++;
      b->data_vaddr = dst;
      b->nsamples = n;
      ndspChnWaveBufAdd(0, b);
      count++;
    }
    if (priming) {
      ndspChnSetPaused(0, false);
      priming = false;
    }
    svcSleepThread(4000000);
  }
}
#ifdef M1
int main(void) {
  gfxInitDefault();
  consoleInit(GFX_TOP, NULL);
  mkdir("sdmc:/diva3ds", 0777);
  FILE *log = fopen("sdmc:/diva3ds/m1.log", "w");
  bool opened =
      audio_open(&audio, "sdmc:/miku3ds/data/psp_game/usrdir/media/afs");
  bool dsp = opened && R_SUCCEEDED(ndspInit());
  Thread t = NULL;
  if (dsp && (pcm = linearAlloc(4 * (DEPTH * BLOCK + RATE)))) {
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    channel(0);
    channel(1);
    int16_t *fx = pcm + 2 * DEPTH * BLOCK;
    memcpy(fx, audio.hit, sizeof audio.hit);
    DSP_FlushDataCache(fx, sizeof audio.hit);
    hit.data_vaddr = fx;
    hit.nsamples = RATE;
    t = threadCreate(worker, NULL, 32768, 0x30, 0, false);
  }
  if (log)
    fprintf(log, "archives=%d dsp=%d thread=%d\n", opened, dsp, t != NULL);
  if (!t)
    error = true;
  bool ended = false;
  unsigned last = 0;
  struct stat st;
  bool stall = stat("sdmc:/diva3ds/m1_test", &st) == 0;
  while (aptMainLoop()) {
    hidScanInput();
    u32 keys = hidKeysDown();
    if (keys & KEY_START)
      break;
    if (t && (keys & KEY_A)) {
      ndspChnWaveBufClear(1);
      ndspChnWaveBufAdd(1, &hit);
    }
    bool failed = error, complete = done;
    bool finish = complete || failed;
    unsigned n = played;
    if (stall && n >= 3 * RATE) {
      stall = false;
      svcSleepThread(180000000);
      if (log)
        fprintf(log, "stall %u -> %u\n", n, (unsigned)played);
    }
    if (!ended && (finish || !last || n / RATE != last / RATE)) {
      const char *msg =
          error      ? "M1 FAIL"
          : complete ? (und || !partial || n != audio.music.frames ? "M1 FAIL"
                                                                   : "M1 PASS")
                     : "PLAY";
      char line[128];
      snprintf(line, sizeof line, "%s frames=%u us=%llu und=%u partial=%u\n",
               msg, n, (unsigned long long)song_time_us(n), (unsigned)und,
               (unsigned)partial);
      printf("\x1b[2J\x1b[H DIVA3DS   /   BGM_PV_67\n\n%s\n A   Hit sound      "
             "START   Exit\n",
             line);
      if (log) {
        fputs(line, log);
        fflush(log);
      }
      last = n ? n : 1;
      ended = finish;
    }
    gfxFlushBuffers();
    gfxSwapBuffers();
    gspWaitForVBlank();
  }
  stop = true;
  if (t) {
    threadJoin(t, UINT64_MAX);
    threadFree(t);
  }
  if (dsp) {
    ndspChnWaveBufClear(0);
    ndspChnWaveBufClear(1);
    ndspExit();
  }
  if (pcm)
    linearFree(pcm);
  if (opened)
    cpk_close(&audio.sound);
  if (log)
    fclose(log);
  gfxExit();
  return error;
}
#else
#include "render/ui.h"
static Game g;
static ndspWaveBuf sfx_buf, voice_buf;
static int16_t *sfx_pcm[SFX_COUNT], *rogo_pcm, *voice_pcm;
static const char *root = "sdmc:/miku3ds/data/psp_game/usrdir/media/afs";
static unsigned pick_title_variant(void) {
  uint64_t r = osGetTime();
  return (r % 25u) == 13u ? 4u : (unsigned)(r % 4u);
}
static void next_demo(int *out_pv, const char **out_skin) {
  static const struct {
    int pv;
    const char *skin;
  } pool[4] = {
      {94, "skin00_000"},
      {84, "skin01_000"},
      {86, "skin03_000"},
      {78, "skin00_000"},
  };
  static unsigned used = 0, last = 4;
  if (used == 0xFu)
    used = 0;
  unsigned avail[4], n = 0;
  for (unsigned i = 0; i < 4; i++)
    if (!(used & (1u << i)) && i != last)
      avail[n++] = i;
  if (!n)
    for (unsigned i = 0; i < 4; i++)
      if (!(used & (1u << i)))
        avail[n++] = i;
  unsigned idx = avail[n ? (unsigned)(osGetTime() % n) : 0];
  used |= 1u << idx;
  last = idx;
  *out_pv = pool[idx].pv;
  *out_skin = pool[idx].skin;
}
static void apply_mix_volumes(const SaveData *s, bool in_pv) {
  float bgm = (float)(in_pv ? s->pv_bgm_vol : s->sys_bgm_vol) / 100.0f;
  float se = (float)s->se_vol / 100.0f;
  float m_bgm[12] = {0}, m_se[12] = {0};
  m_bgm[0] = m_bgm[1] = bgm;
  m_se[0] = m_se[1] = se;
  ndspChnSetMix(0, m_bgm);
  ndspChnSetMix(1, m_se);
  ndspChnSetMix(2, m_se);
  ndspChnSetMix(4, m_se);
}
static void play_sfx(int id) {
  if (id < 0 || id >= SFX_COUNT || !sfx_pcm[id] || !audio.sfx[id].frames)
    return;
  ndspChnWaveBufClear(2);
  memset(&sfx_buf, 0, sizeof sfx_buf);
  sfx_buf.data_vaddr = sfx_pcm[id];
  sfx_buf.nsamples = audio.sfx[id].frames;
  ndspChnWaveBufAdd(2, &sfx_buf);
}
// NDSP consumes updates asynchronously. Keep storage alive if the DSP
// is suspended; callers must not overwrite a pending pointer.
static void retire_pcm(int ch,int16_t **ptr){
  ndspChnWaveBufClear(ch);
  u32 start=ndspGetFrameCount();
  u64 deadline=osGetTime()+40;
  while((u32)(ndspGetFrameCount()-start)<3){
    if(osGetTime()>=deadline || !aptIsActive() || aptShouldClose())return;
    svcSleepThread(1000000);
  }
  linearFree(*ptr);
  *ptr=NULL;
}
static bool play_result_voice(unsigned char_id, unsigned rank, unsigned var,
                              FILE *log) {
  if (voice_pcm) {
    retire_pcm(4, &voice_pcm);
    if(voice_pcm)return false;
  }
  char vname[32] = {0};
  bool ok = audio_load_result_voice(&audio, root, char_id, rank, var, vname,
                                    sizeof vname) &&
            audio.voice.frames > 0;
  if (ok) {
    size_t bytes = (size_t)audio.voice.frames * 4u;
    voice_pcm = linearAlloc(bytes);
    if (voice_pcm) {
      memcpy(voice_pcm, audio.voice.pcm, bytes);
      DSP_FlushDataCache(voice_pcm, bytes);
      ndspChnWaveBufClear(4);
      memset(&voice_buf, 0, sizeof voice_buf);
      voice_buf.data_vaddr = voice_pcm;
      voice_buf.nsamples = audio.voice.frames;
      ndspChnWaveBufAdd(4, &voice_buf);
    } else {
      ok = false;
    }
    free(audio.voice.pcm);
    audio.voice.pcm = NULL;
  }
  if (log) {
    fprintf(log, "voice=%s ok=%d\n", vname, (int)ok);
    fflush(log);
  }
  return ok;
}
static bool reload_hit_se(int idx) {
  if (!pcm)
    return false;
  ndspChnWaveBufClear(1);
  if (!audio_load_hit_se(&audio, root, idx))
    return false;
  if (idx <= 0 || !audio.hit_frames) {
    memset(&hit, 0, sizeof hit);
    return true;
  }
  int16_t *fx = pcm + 2 * DEPTH * BLOCK;
  memcpy(fx, audio.hit, sizeof audio.hit);
  DSP_FlushDataCache(fx, sizeof audio.hit);
  memset(&hit, 0, sizeof hit);
  hit.data_vaddr = fx;
  hit.nsamples = audio.hit_frames;
  return true;
}
static bool play_rogo(unsigned idx) {
  if (rogo_pcm) {
    retire_pcm(2, &rogo_pcm);
    if(rogo_pcm)return false;
  }
  if (!audio_load_rogo(&audio, root, idx) || !audio.rogo.frames)
    return false;
  size_t bytes = (size_t)audio.rogo.frames * 4;
  rogo_pcm = linearAlloc(bytes);
  if (!rogo_pcm) {
    free(audio.rogo.pcm);
    audio.rogo.pcm = NULL;
    return false;
  }
  memcpy(rogo_pcm, audio.rogo.pcm, bytes);
  free(audio.rogo.pcm);
  audio.rogo.pcm = NULL;
  DSP_FlushDataCache(rogo_pcm, bytes);
  ndspChnWaveBufClear(2);
  memset(&sfx_buf, 0, sizeof sfx_buf);
  sfx_buf.data_vaddr = rogo_pcm;
  sfx_buf.nsamples = audio.rogo.frames;
  ndspChnWaveBufAdd(2, &sfx_buf);
  return true;
}
static int preview_core;
static void preview_worker(void *arg) {
  if (!audio_preview(&audio, root, (int)(intptr_t)arg)) {
    error = true;
    return;
  }
  if (!stop)
    worker(NULL);
}
static Thread start_preview(int pv) {
  played = und = partial = 0;
  stop = done = error = paused = false;
  memset(q, 0, sizeof q);
  channel(0);
  apply_mix_volumes(&g.save, pv > 0);
  Thread th = threadCreate(preview_worker, (void *)(intptr_t)pv, 49152, 0x25,
                           preview_core, false);
  if (!th && preview_core)
    th = threadCreate(preview_worker, (void *)(intptr_t)pv, 49152, 0x25, 0, false);
  if (!th)
    cpk_close(&audio.sound);
  return th;
}
static Thread start_edit_stream(int pv, int start_us) {
  if (!audio_edit_open(&audio, root, pv, start_us))
    return NULL;
  played = und = partial = 0;
  stop = done = error = paused = false;
  memset(q, 0, sizeof q);
  channel(0);
  channel(1);
  if (audio.hit_frames) {
    int16_t *fx = pcm + 2 * DEPTH * BLOCK;
    memcpy(fx, audio.hit, sizeof audio.hit);
    DSP_FlushDataCache(fx, sizeof audio.hit);
    hit.data_vaddr = fx;
    hit.nsamples = audio.hit_frames;
  }
  Thread th = threadCreate(worker, NULL, 32768, 0x28, 0, false);
  if (!th)
    cpk_close(&audio.sound);
  return th;
}
static void stop_preview(Thread *th) {
  if (!*th)
    return;
  stop = true;
  threadJoin(*th, UINT64_MAX);
  threadFree(*th);
  *th = NULL;
  ndspChnWaveBufClear(0);
  cpk_close(&audio.sound);
}
static Thread start_song(void) {
  bool chart_ok = true;
  if (g.edit_active)
    game_reset_play_state(&g);
  else
    chart_ok = load_chart(&g, root);
  if (!chart_ok || !audio_song(&audio, root, g.pv[g.sel]))
    return NULL;
  played = und = partial = 0;
  stop = done = error = paused = false;
  memset(q, 0, sizeof q);
  memset(&hit, 0, sizeof hit);
  channel(0);
  channel(1);
  int16_t *fx = pcm + 2 * DEPTH * BLOCK;
  memcpy(fx, audio.hit, sizeof audio.hit);
  DSP_FlushDataCache(fx, sizeof audio.hit);
  hit.data_vaddr = fx;
  hit.nsamples = audio.hit_frames ? audio.hit_frames : 1u;
  Thread th = threadCreate(worker, NULL, 32768, 0x24, 0, false);
  if (!th)
    cpk_close(&audio.sound);
  return th;
}
static void finish_song(Thread th) {
  stop = true;
  threadJoin(th, UINT64_MAX);
  threadFree(th);
  ndspChnWaveBufClear(0);
  ndspChnWaveBufClear(1);
  cpk_close(&audio.sound);
}
static RhythmTouch touch;
static unsigned physical, physical_up, physical_down;
static void judge_input(int t, unsigned game_down, unsigned game_up, unsigned game_held, bool simulated) {
  bool hit_note = simulated || !touch.ready
      ? judge(&g,t,game_down,game_up,game_held)
      : rhythm_judge_batch(&g,t,&touch,physical,physical_down,physical_up);
  if (hit_note && g.hit_se > 0 &&
      hit.data_vaddr && hit.nsamples) {
    ndspChnWaveBufClear(1);
    ndspChnWaveBufAdd(1, &hit);
  }
}
static unsigned buttons(int mode, unsigned *touch_down, unsigned *kdown_out) {
  const u32 map[] = {KEY_X,      KEY_A,     KEY_B,     KEY_Y, KEY_DUP,
                     KEY_DRIGHT, KEY_DDOWN, KEY_DLEFT, KEY_L, KEY_R};
  u32 held = hidKeysHeld();
  u32 kd = hidKeysDown();
  unsigned keys = 0, kdown = 0;
  *touch_down = 0;
  for (int i = 0; i < 10; i++) {
    if (held & map[i])
      keys |= 1u << i;
    if (kd & map[i])
      kdown |= 1u << i;
  }
  physical_up=physical & ~keys;
  physical_down=kdown | (keys & ~physical);
  physical=keys;
  // libctru hidScanInput uses the newest entry only. Read intervening
  // samples too so that a complete tap inside one render interval survives.
  if (mode == PLAY && hidSharedMem && hidSharedMem[46] < 8) {
    unsigned pulse=0;
    unsigned wrap=hidSharedMem[42], last = hidSharedMem[46], samples[16];
    for (unsigned i=0; i<16; i++) samples[i] = hidSharedMem[50+i];
    // After a full lap an unchanged cursor still contains eight new samples.
    if (last<8 && touch.ready && touch.wrap!=wrap && last>=touch.index)
      touch.index=last, touch.full=true;
    touch.wrap=wrap;
    unsigned zone=rhythm_touch_read(&touch,samples,last,&pulse);
    keys |= zone;
    *touch_down |= pulse;
  } else {
    touch.ready=false;
    touch.zone=0;
    if ((mode==PLAY ? held : kd) & KEY_TOUCH) {
      touchPosition p;
      hidTouchRead(&p);
      unsigned tk=ui_touch(mode,p.px,p.py);
      if (mode==PLAY) keys |= tk;
      else *touch_down=tk;
    }
  }
  if (kdown_out)
    *kdown_out = kdown;
  return keys;
}
#ifdef MODEL_AUDIT
#include "../../tests/model_audit.inc"
#endif
static void software_fallback(void) {
  renderer_close();
  gfxSetScreenFormat(GFX_TOP, GSP_RGB565_OES);
  gfxScreenSwapBuffers(GFX_TOP, false);
  if (aptIsActive() && !aptShouldClose())
    gspWaitForVBlank();
  transparent_play = false;
}
int main(void) {
  struct stat pack;
  bool english = true;
  for (unsigned i = 0; i < ARCHIVE_COUNT; i++) {
    char path[100];
    snprintf(path, sizeof path, "sdmc:/diva3ds/english/diva2ex%s.cpk",
             archives[i]);
    if (stat(path, &pack) != 0 || pack.st_size < 16) {
      english = false;
      break;
    }
  }
  if (english)
    root = "sdmc:/diva3ds/english";
  osSetSpeedupEnable(true);
  gfxInit(GSP_BGR8_OES, GSP_RGB565_OES, false);
  bool dsp = R_SUCCEEDED(ndspInit());
  if (dsp && R_SUCCEEDED(APT_SetAppCpuTimeLimit(25)))
    preview_core = 1;
  bool sfx_ok = false;
  if (dsp) {
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    pcm = linearAlloc(4 * (DEPTH * BLOCK + RATE));
    channel(1);
    channel(2);
    channel(4);
    sfx_ok = audio_load_sfx(&audio, root);
    if (sfx_ok && pcm && audio.hit_frames) {
      int16_t *fx = pcm + 2 * DEPTH * BLOCK;
      memcpy(fx, audio.hit, sizeof audio.hit);
      DSP_FlushDataCache(fx, sizeof audio.hit);
      memset(&hit, 0, sizeof hit);
      hit.data_vaddr = fx;
      hit.nsamples = audio.hit_frames;
    }
    if (sfx_ok) {
      for (int i = 0; i < SFX_COUNT; i++) {
        if (!audio.sfx[i].frames)
          continue;
        size_t bytes = (size_t)audio.sfx[i].frames * 4;
        sfx_pcm[i] = linearAlloc(bytes);
        if (!sfx_pcm[i]) {
          sfx_ok = false;
          break;
        }
        memcpy(sfx_pcm[i], audio.sfx[i].pcm, bytes);
        DSP_FlushDataCache(sfx_pcm[i], bytes);
        free(audio.sfx[i].pcm);
        audio.sfx[i].pcm = NULL;
      }
    }
  }
  mkdir("sdmc:/diva3ds", 0777);
  FILE *log = fopen("sdmc:/diva3ds/m10.log", "w");
  struct stat st;
  bool test = stat("sdmc:/diva3ds/m10_test", &st) == 0;
  const char *video_path="sdmc:/diva3ds/video.cfg";
  bool loaded_save = save_load(&g.save, profile_path(g.profile));
  g.has_save = loaded_save;
  g.test_catalog = test;
  if (!loaded_save && !strcmp(root, "sdmc:/diva3ds/english"))
    g.save.lang = 1;
  bool cat_ok = catalog(&g, root);
  bool art_ok = cat_ok && art_init(root);
  int mode = pcm && cat_ok && art_ok ? MENU : FAIL;
  if (log) {
    fprintf(log,
            "art=%d songs=%d save=%d sfx=%d (dsp=%d pcm=%d cat=%d art_init=%d "
            "hit_f=%u)\n",
            mode == MENU, g.songs, (int)loaded_save, (int)sfx_ok, (int)dsp,
            (int)(pcm != NULL), (int)cat_ok, (int)art_ok,
            (unsigned)audio.hit_frames);
    fflush(log);
  }
  bool gpu = mode == MENU && stat("sdmc:/diva3ds/low_detail", &st) != 0 &&
             renderer_open(root, log);
  if (log) {
    bool is_n3ds = false;
    APT_CheckNew3DS(&is_n3ds);
    fprintf(log, "gpu=%d\n", gpu);
    fprintf(log, "model=%s build=%s linear_free=%u\n",
            is_n3ds ? "n3ds" : "o3ds",
#ifdef OLD3DS
            "o3ds-build",
#else
            "default",
#endif
            (unsigned)linearSpaceFree());
    fflush(log);
    fsync(fileno(log));
  }
  video_load(&g,video_path);
  if (gpu && !renderer_video(g.graphics)) {
    g.graphics=VIDEO_PERFORMANCE;
    renderer_video(g.graphics);
  }
  unsigned saved_graphics=g.graphics;
  bool saved_fps=g.fps60;
  bool software_top = !gpu;
  if (software_top) {
    gfxSetScreenFormat(GFX_TOP, GSP_RGB565_OES);
    gfxScreenSwapBuffers(GFX_TOP, false);
    gspWaitForVBlank();
  }
  transparent_play = gpu;
#ifdef MODEL_AUDIT
  if (gpu && log)
    audit_models(log);
  return 0;
#endif
  char song_module[16] = {0};
  int test_pv = 67, test_diff = 3, autoplay = 1;
  if (test) {
    FILE *fp = fopen("sdmc:/diva3ds/m10_test", "r");
    if (fp) {
      int id;
      if (fscanf(fp, "%d %d %d", &id, &test_diff, &autoplay) >= 1)
        test_pv = id;
      fclose(fp);
    }
  }
  if (test && mode == MENU)
    for (int i = 0; i < g.songs; i++)
      if (g.pv[i] == test_pv) {
        g.sel = i;
        g.diff = (unsigned)test_diff < 4 ? test_diff : 3;
        g.save.last_diff = (uint8_t)g.diff;
      }
  if (mode == MENU)
    mode = test ? TITLE : BOOT;
  int boot_step = 0, boot_alpha = 255;
  bool sega_played = false, fade_is_white = true;
  unsigned rogo_idx = 0, title_variant = 0, last_tick_bucket = 0;
  int attract_step = 1, hit_se_loaded = 1;
  bool stamp_played = false;
  uint64_t title_since = 0, title_animation = 0;
  uint64_t boot_start = osGetTime(), result_start_ms = 0, fade_start_ms = 0,
           ending_start_ms = 0;
  int track = 0;
  uint64_t fade_start = 0;
  uint64_t teleport_start = 0;
  uint64_t load_time = 0, preview_idle_ms = osGetTime();
  unsigned prev = 0, frames = 0, renders = 0, menu = 0;
  int last_t = 0;
  bool preview_tried = false;
  u64 begin = 0, render_due = 0, ui_ticks = 0, scene_ticks = 0;
  unsigned samples = 0;

  Thread th = NULL, preview_th = NULL;
  Movie *movie = NULL;
  int saved_sel = 0, saved_diff = 0;
  int prepare_target = PV_START;
  unsigned load_idx = 0;
  uint64_t play_sec_ms = osGetTime(), shop_tick_ms = osGetTime();
  float home_yaw = 0.0f, home_zoom = 0.0f;
  uint64_t home_cam_ms = osGetTime(), room_begin=0;
  float room_pitch=0;
  bool room_auto=true,room_fixed=false;
  uint64_t mod_debounce_ms = 0;
  int pending_mod_sel = 0;
  bool replay_boot = false;
  u32 deferred_start = 0;
  static uint16_t overlay[400 * 240];
  static uint16_t bottom_image[320 * 240] __attribute__((aligned(32)));
  while (aptMainLoop()) {
    hidScanInput();
    u32 raw = hidKeysDown();
    raw |= deferred_start;
    deferred_start = 0;
    bool judging = false;
    u32 raw_held = hidKeysHeld();
    if ((raw_held & (KEY_START | KEY_SELECT)) == (KEY_START | KEY_SELECT))
      break;
    if ((raw & KEY_START) && (mode == FAIL))
      break;
    unsigned touch_down = 0, kdown = 0;
    unsigned held = buttons(g.lesson ? PLAY : mode, &touch_down, &kdown),
             down = (held & ~prev) | touch_down, up = prev & ~held;
    if (mode == PLAY)
      down |= kdown;
    prev = held;
    uint64_t now_tick_ms = osGetTime();
    if (now_tick_ms - play_sec_ms >= 1000u) {
      play_sec_ms = now_tick_ms;
      if (mode != BOOT && mode != ONBOARD && g.save.play_time_sec < 3599999u)
        g.save.play_time_sec++;
    }
    unsigned dt_ui_ms = (unsigned)(now_tick_ms - shop_tick_ms);
    bool ui_timer_expired = false;
    bool shop_timer_expired = false;
    if (mode == SHOP && (g.shop_sub == 1 || g.shop_sub == 3)) {
      if (dt_ui_ms < 500u)
        g.shop_msg_ms += dt_ui_ms;
      if (g.shop_msg_ms >= 1000u) {
        g.shop_sub = 0;
        g.shop_msg_ms = 0;
        ui_timer_expired = true;
        shop_timer_expired = true;
      }
    } else {
      g.shop_msg_ms = 0;
    }
    if (g.edit_msg_ms > 0) {
      if (dt_ui_ms < 500u) {
        if (g.edit_msg_ms <= dt_ui_ms) {
          g.edit_msg_ms = 0;
          g.edit_msg[0] = '\0';
          ui_timer_expired = true;
        } else {
          g.edit_msg_ms -= dt_ui_ms;
        }
      }
    }
    shop_tick_ms = now_tick_ms;
    bool start_hit = (raw & KEY_START) || (down & UI_KEY_START);
    int t = last_t;
    if (mode != TITLE || down || raw || g.title_menu)
      title_since = osGetTime();
    if (mode == NOTICE) {
      if (down & 2 || start_hit) {
        mode = TITLE;
        title_since = osGetTime();
        fade_start_ms = osGetTime();
        fade_is_white = true;
      }
    } else if (mode == OPENING) {
      uint16_t *mov_fb =
          gpu ? overlay
              : (uint16_t *)gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
      if (down || raw || !movie_frame(movie, mov_fb)) {
        bool skipped = (down != 0 || raw != 0);
        movie_close(movie);
        movie = NULL;
        title_since = osGetTime();
        track = 0;
        preview_tried = false;
        attract_step = 0;
        title_variant = pick_title_variant();
        if (!skipped) {
          replay_boot = true;
          mode = BOOT;
          boot_step = 1;
          boot_start = osGetTime();
          sega_played = false;
          rogo_idx = (unsigned)(osGetTime() % 9u);
        } else {
          mode = TITLE;
          g.title_menu = false;
          fade_start_ms = osGetTime();
          fade_is_white = true;
        }
        if (log) {
          fprintf(log, "opening end skipped=%d %llu\n", (int)skipped,
                  (unsigned long long)title_since);
          fflush(log);
        }
      } else {
        uint16_t *bot_fb =
            (uint16_t *)gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
        memset(bot_fb, 0, 320 * 240 * 2);
        if (gpu) {
          GSPGPU_FlushDataCache(bot_fb, 320 * 240 * 2);
          renderer_draw_2d(overlay, true);
          gfxScreenSwapBuffers(GFX_BOTTOM, false);
        } else {
          gfxFlushBuffers();
          gfxSwapBuffers();
          gspWaitForVBlank();
        }
        continue;
      }
    } else if (!test && mode == TITLE && !g.title_menu &&
               osGetTime() - title_since >= 15000) {
      title_since = osGetTime();
      fade_start_ms = osGetTime();
      fade_is_white = true;
      stop_preview(&preview_th);
      preview_tried = false;
      track = 0;
      if (attract_step != 0 && dsp) {
        movie = movie_open("sdmc:/diva3ds/opening.dvf");
        if (movie) {
          mode = OPENING;
          if (log) {
            fprintf(log, "opening start %llu\n",
                    (unsigned long long)osGetTime());
            fflush(log);
          }
          continue;
        }
      }
      if (gpu && dsp) {
        int demo_pv = 86;
        const char *demo_skin = "skin03_000";
        next_demo(&demo_pv, &demo_skin);
        saved_sel = g.sel;
        saved_diff = g.diff;
        bool found_demo = false;
        for (int j = 0; j < g.songs; j++)
          if (g.pv[j] == demo_pv) {
            g.sel = j;
            found_demo = true;
            break;
          }
        g.diff = 1;
        if (found_demo && renderer_set_pv(root, demo_pv, demo_skin, log)) {
          if (dsp)
            apply_mix_volumes(&g.save, true);
          th = start_song();
        } else {
          th = NULL;
        }
        if (th) {
          mode = DEMO;
          last_t = 0;
          frames = renders = 0;
          attract_step = 1;
          if (log) {
            fprintf(log, "demo start pv=%d skin=%s\n", demo_pv, demo_skin);
            fflush(log);
          }
        } else {
          g.sel = saved_sel;
          g.diff = saved_diff;
          attract_step = 0;
          title_variant = pick_title_variant();
        }
      } else {
        attract_step = 0;
        title_variant = pick_title_variant();
      }
    } else if (mode == DEMO) {
      t = (int)song_time_us(played) + g.chart.start * 10;
      dsc_state_at(&g.chart, t, &g.pv_state);
      if (done || error || played >= RATE * 30u || raw || down) {
        finish_song(th);
        th = NULL;
        g.sel = saved_sel;
        g.diff = saved_diff;
        mode = TITLE;
        g.title_menu = false;
        title_since = osGetTime();
        track = 0;
        preview_tried = false;
        title_variant = pick_title_variant();
        fade_start_ms = osGetTime();
        fade_is_white = true;
      } else
        frames++;
    } else if (mode == BOOT) {
      uint64_t el = osGetTime() - boot_start;
      uint64_t dur = (boot_step == 0) ? 6000u : 3000u;
      if (start_hit) {
        ndspChnWaveBufClear(2);
        boot_step = 4;
      } else if ((down & 6) || el >= dur) {
        if (boot_step == 1)
          ndspChnWaveBufClear(2);
        boot_step++;
        boot_start = osGetTime();
        el = 0;
        dur = 3000u;
      }
      if (boot_step >= 4) {
        if (rogo_pcm) {
          retire_pcm(2, &rogo_pcm);
        }
        art_boot(NULL, root, -1, 0);
        mode = replay_boot ? TITLE : NOTICE;
        replay_boot = false;
        title_since = osGetTime();
        preview_idle_ms = osGetTime();
        fade_start_ms = osGetTime();
      } else {
        if (boot_step == 1 && !sega_played && el >= 500u) {
          bool ok = play_rogo(rogo_idx);
          sega_played = true;
          if (log) {
            fprintf(log, "rogo=%02u ok=%d\n", (rogo_idx % 9u) + 1u, (int)ok);
            fflush(log);
          }
        }
        if (boot_step == 0) {
          boot_alpha = el < 500u    ? (int)(el * 255u / 500u)
                       : el > 5500u ? (int)((6000u - el) * 255u / 500u)
                                    : 255;
        } else {
          boot_alpha = el < 500u    ? (int)(el * 255u / 500u)
                       : el > 2500u ? (int)((3000u - el) * 255u / 500u)
                                    : 255;
        }
        if (boot_alpha < 0)
          boot_alpha = 0;
        if (boot_alpha > 255)
          boot_alpha = 255;
      }
    } else if (front_mode(mode)) {
      last_t = 0;
      t = (int)(osGetTime() % 600000);
      int old = mode, ps = g.sel, pd = g.diff, pm = g.mod_sel, ph = g.home_sel,
          pr = g.rhythm_sel, pt = g.title_sel, pc = g.confirm_sel,
          pse = g.hit_se, off = g.save.audio_offset_ms, nf = g.save.no_fail,
          psp_notes = g.save.psp_notes, lang = g.save.lang, po = g.option_sel, pni = g.note_index,
          prp = g.room_play, old_as = g.save.autosave,
          old_ob = g.onboard_step, old_pk = g.popup_kind,
          old_pvvol = g.save.pv_bgm_vol, old_sysvol = g.save.sys_bgm_vol,
          old_sevol = g.save.se_vol, old_inst = g.save.install_data,
          old_ss = g.shop_stage, old_sc = g.shop_cat, old_st = g.shop_tab,
          old_ssel = g.shop_sel, old_rs = g.room_sel, old_rm = g.room_menu_sel,
          old_cs = g.char_sel, old_ml = g.mod_list_sel, old_rc = g.rec_sel,
          old_hl = g.help_list_sel, old_he = g.help_equipped,
          old_ed = g.edit_sel, old_ah = g.adhoc_sel;
      int old_locked=g.locked_row;
      bool old_tm = g.title_menu, old_pmute = g.preview_muted;
      if (test) {
        menu++;
        if (menu == 80) {
          g.title_menu = true;
          down = 2;
        } else if (menu == 155 || menu == 235 || menu == 298 || menu == 345 ||
                   menu == 400 || menu == 450)
          down = 2;
      }
      bool cam_mode = (mode == HOME || mode == MODULE || mode == MODULE_LIST ||
                       mode == ROOM || mode == ROOM_INSIDE);
      if (cam_mode) {
        uint64_t now_ms = osGetTime();
        float dt = (float)(now_ms - home_cam_ms) * 0.001f;
        home_cam_ms = now_ms;
        if (dt > 0.1f)
          dt = 0.1f;
        circlePosition cp = {0, 0};
        hidCircleRead(&cp);
        float dx = (cp.dx > 20 || cp.dx < -20) ? (float)cp.dx / 156.0f : 0.0f;
        float dy = (cp.dy > 20 || cp.dy < -20) ? (float)cp.dy / 156.0f : 0.0f;
        if (mode==ROOM_INSIDE) {
          if (!room_begin) {
            room_begin=now_ms;
            room_auto=true;
            room_fixed=false;
            home_zoom=home_yaw=room_pitch=0.f;
          }
          bool view=g.room_view_only && !g.popup_kind;
          bool lock_combo=view && (raw_held&KEY_L) && (raw_held&KEY_DUP);
          if (room_auto) {
            float elapsed=(now_ms-room_begin)*.001f;
            home_yaw=38.961f*sinf(elapsed*.26f);
            home_zoom=.46f+.38f*cosf(elapsed*.33f);
          }
          if (lock_combo && (raw&(KEY_L|KEY_DUP))) {
            room_fixed=!room_fixed;
            room_auto=!room_fixed;
          }
          if (view && (raw&KEY_SELECT)) {
            room_auto=true;
            room_fixed=false;
            home_zoom=home_yaw=room_pitch=0.f;
          }
          if (view && !room_fixed && !lock_combo) {
            int zoom=!!(held&16)-!!(held&64);
            if (dx || dy || zoom) room_auto=false;
            home_yaw+=dx*dt*80.f;
            room_pitch=fminf(5.f,fmaxf(-4.f,room_pitch+dy*dt*4.f));
            home_zoom=fminf(1.f,fmaxf(-.9f,home_zoom+zoom*dt));
          }
          renderer_room_camera(room_pitch,room_auto,room_fixed);
        } else {
          home_yaw+=dx*dt*60.f;
          home_zoom=fminf(1.f,fmaxf(-1.f,home_zoom-dy*dt));
          if (raw&KEY_SELECT) home_yaw=home_zoom=0.f;
        }
      } else {
        home_cam_ms = osGetTime();
        home_yaw = 0.0f;
        home_zoom = 0.0f;
      }
      g.practice_keys = held;
      if (g.practice_hold && g.practice_ms < 600)
        g.practice_ms += dt_ui_ms;
      if (g.intro_ms) {
        if (start_hit || down || dt_ui_ms >= g.intro_ms) {
          g.intro_ms=0;
          ui_timer_expired=true;
        }
        else g.intro_ms-=dt_ui_ms;
        down=0;
        start_hit=false;
      }
      if (mode==ROOM_INSIDE) {
        room_tick(&g,test);
        static u64 ring_ms;
        if (g.timer_ring && now_tick_ms>=ring_ms) {
          play_sfx(SFX_POPUP);
          ring_ms=now_tick_ms+1500;
        }
      }
      if (teleport_start) {
        if (osGetTime()-teleport_start >= TELEPORT_MS) {
          teleport_start=0;
          mode=PREPARE;
        }
      } else {
        mode = front_input(&g, mode, down, start_hit, false,
                         cam_mode ? false : (raw & KEY_SELECT));
        if (old==CONFIRM && mode==PREPARE && gpu && !g.edit_active && !g.from_tutorial) {
          teleport_start=osGetTime();
          mode=CONFIRM;
        }
      }
      if (old==OPTIONS && (saved_graphics!=g.graphics || saved_fps!=g.fps60)) {
        if (gpu && saved_graphics!=g.graphics && !renderer_video(g.graphics)) {
          // Skip an unavailable mode in either direction (e.g. no_stereo).
          unsigned step=(g.graphics+VIDEO_COUNT-saved_graphics)%VIDEO_COUNT;
          unsigned alternative=(g.graphics+step)%VIDEO_COUNT;
          g.graphics=renderer_video(alternative)?alternative:saved_graphics;
        }
        render_due=0;
        if (!test && !video_store(&g,video_path))
          perror("video.cfg");
        saved_graphics=g.graphics;
        saved_fps=g.fps60;
      }
      if ((old == SHOP || old == MODULE || old == MODULE_LIST) &&
          mode != SHOP && mode != MODULE && mode != MODULE_LIST)
        art_free_thumb();
      if (g.shop_sfx) {
        play_sfx(g.shop_sfx == 1   ? SFX_BUY
                 : g.shop_sfx == 2 ? SFX_NO_BUY
                                   : SFX_ERR);
        if (g.shop_sfx == 1 && !test)
          save_store(&g.save, profile_path(g.profile));
        g.shop_sfx = 0;
      }
      if (g.onboard_action == 1) {
        if (test || save_store(&g.save, profile_path(g.profile))) {
          g.has_save = true;
          g.intro_ms=INTRO_MS;
          mode = HOME;
          play_sfx(SFX_OK);
        } else {
          g.save.autosave = 0;
          g.onboard_step = 10;
          g.onboard_msg = 3;
          play_sfx(SFX_CANCEL);
        }
        g.onboard_action = 0;
      } else if (g.onboard_action == 3) {
        g.onboard_action = 0;
        play_sfx(SFX_OK);
      }
      if (old == ONBOARD && mode == HOME && !g.has_save && !g.save.autosave)
        g.intro_ms=INTRO_MS;
      if (g.manual_save == 2) {
        bool ok_s = test || save_store(&g.save, profile_path(g.profile));
        g.manual_save = ok_s ? 1 : -1;
        g.popup_kind = ok_s ? POPUP_HOME_SAVE_OK : POPUP_HOME_SAVE_FAIL;
        play_sfx(ok_s ? SFX_OK : SFX_ERR);
      }
      bool edit_was_playing = g.edit_playing;
      if (mode == NOTES && (raw & KEY_SELECT) && g.popup_kind == POPUP_NONE) {
        g.edit_playing = !g.edit_playing;
        if (g.edit_playing) {
          g.edit_play_base_us = g.edit_cursor_us;
          play_sfx(SFX_OK);
        } else {
          play_sfx(SFX_CANCEL);
        }
      }
      if ((old == EDIT || old == EDIT_SELECT || old == NOTES) &&
          mode != EDIT && mode != EDIT_SELECT && mode != NOTES) {
        g.edit_playing = false;
        art_free_edit();
      }
      if (mode == NOTES && g.edit_playing && !edit_was_playing) {
        /* Handled by edit stream block below */
      } else if (mode == NOTES && g.edit_playing && preview_th &&
                 track >= 10000) {
        int prev_cur = g.edit_cursor_us;
        int next_cur = g.edit_play_base_us + (int)song_time_us(played);
        if (next_cur > 599500000)
          next_cur = 599500000;
        g.edit_cursor_us = next_cur;
        g.note_index = chart_nearest_note(&g.chart, g.edit_cursor_us);
        if (g.hit_se > 0 && dsp && hit.data_vaddr && hit.nsamples) {
          for (unsigned ni = 0; ni < g.chart.count && ni < 1024u; ni++) {
            int nh = g.chart.notes[ni].hit;
            if (nh > prev_cur && nh <= next_cur) {
              ndspChnWaveBufClear(1);
              ndspChnWaveBufAdd(1, &hit);
              break;
            }
          }
        }
        if (done || error) {
          g.edit_playing = false;
        }
      }
      if (g.edit_save_req) {
        bool valid_sel = (g.sel >= 0 && g.sel < g.songs);
        bool ok_e = valid_sel && edit_chart_save("sdmc:/diva3ds", g.pv[g.sel],
                                                 g.diff, &g.chart);
        g.edit_save_req = false;
        if (ok_e) {
          g.edit_dirty = false;
          g.edit_has_custom = true;
          snprintf(g.edit_msg, sizeof g.edit_msg, "SAVED");
          play_sfx(SFX_OK);
          if (g.edit_exit_after_save) {
            g.edit_exit_after_save = false;
            g.edit_active = false;
            g.edit_playing = false;
            mode = EDIT_SELECT;
          }
        } else {
          g.edit_exit_after_save = false;
          snprintf(g.edit_msg, sizeof g.edit_msg, "SAVE FAILED");
          play_sfx(SFX_ERR);
        }
        g.edit_msg_ms = 1500u;
      }
      if (g.edit_del_req) {
        bool valid_sel = (g.sel >= 0 && g.sel < g.songs);
        bool ok_d =
            valid_sel && edit_chart_delete("sdmc:/diva3ds", g.pv[g.sel]);
        g.edit_del_req = false;
        if (ok_d) {
          g.edit_has_custom = false;
          snprintf(g.edit_msg, sizeof g.edit_msg, "CUSTOM DELETED");
          play_sfx(SFX_CANCEL);
        } else {
          g.edit_has_custom =
              valid_sel && edit_chart_exists("sdmc:/diva3ds", g.pv[g.sel]);
          snprintf(g.edit_msg, sizeof g.edit_msg, "DELETE FAILED");
          play_sfx(SFX_ERR);
        }
        g.edit_msg_ms = 1500u;
      }
      if (old != mode && log) {
        fprintf(log, "screen=%d time_ms=%llu\n", mode,
                (unsigned long long)osGetTime());
        fflush(log);
      }
      if (old_pk == POPUP_NONE && g.popup_kind != POPUP_NONE) {
        play_sfx(SFX_POPUP);
      } else if (old == TITLE && !old_tm && g.title_menu && mode == TITLE) {
        play_sfx(SFX_TITLE_OK);
      } else if (old != mode) {
        play_sfx(mode == CONFIRM ? SFX_POPUP
                 : (down & 4)    ? SFX_CANCEL
                                 : SFX_OK);
        if ((mode == HOME || mode == MENU || mode == LOADING) &&
            !(old == MENU && mode == MENU_DIFF) &&
            !(old == MENU_DIFF && mode == MENU)) {
          fade_start_ms = osGetTime();
          fade_is_white = true;
        }
      } else if (pd != g.diff) {
        play_sfx(SFX_TAB);
      } else if (pse != g.hit_se && mode == PV_START) {
        if (g.hit_se != hit_se_loaded && reload_hit_se(g.hit_se))
          hit_se_loaded = g.hit_se;
        if (g.hit_se > 0 && dsp && hit.data_vaddr && hit.nsamples) {
          ndspChnWaveBufClear(1);
          ndspChnWaveBufAdd(1, &hit);
        } else {
          play_sfx(SFX_MOVE);
        }
      } else if (old_locked!=g.locked_row || ps != g.sel || pm != g.mod_sel || ph != g.home_sel ||
                 pr != g.rhythm_sel || pt != g.title_sel ||
                 pc != g.confirm_sel || old_tm != g.title_menu ||
                 po != g.option_sel || pni != g.note_index ||
                 prp != g.room_play || psp_notes != g.save.psp_notes || lang != g.save.lang ||
                 off != g.save.audio_offset_ms || nf != g.save.no_fail ||
                 old_as != g.save.autosave || old_ob != g.onboard_step ||
                 old_pmute != g.preview_muted || old_ss != g.shop_stage ||
                 old_sc != g.shop_cat || old_st != g.shop_tab ||
                 old_ssel != g.shop_sel || old_rs != g.room_sel ||
                 old_rm != g.room_menu_sel || old_cs != g.char_sel ||
                 old_ml != g.mod_list_sel || old_rc != g.rec_sel ||
                 old_hl != g.help_list_sel || old_he != g.help_equipped ||
                 old_ed != g.edit_sel || old_ah != g.adhoc_sel ||
                 old_pvvol != g.save.pv_bgm_vol ||
                 old_sysvol != g.save.sys_bgm_vol ||
                 old_sevol != g.save.se_vol || old_inst != g.save.install_data) {
        play_sfx(SFX_MOVE);
      }
      if (dsp && (old_pvvol != g.save.pv_bgm_vol ||
                  old_sysvol != g.save.sys_bgm_vol ||
                  old_sevol != g.save.se_vol))
        apply_mix_volumes(&g.save, false);
      if (!test && old != ONBOARD && mode != ONBOARD && (off != g.save.audio_offset_ms || nf != g.save.no_fail ||
                    psp_notes != g.save.psp_notes || lang != g.save.lang || old_as != g.save.autosave ||
                    old_pvvol != g.save.pv_bgm_vol ||
                    old_sysvol != g.save.sys_bgm_vol ||
                    old_sevol != g.save.se_vol ||
                    old_inst != g.save.install_data))
        save_store(&g.save, profile_path(g.profile));
      bool valid_pv = (g.sel >= 0 && g.sel < g.songs);
      // The full 512x512 start image is only consumed after confirmation.
      if (valid_pv && (mode == PREPARE || mode == PV_START) &&
          !(g.edit_active
                ? art_select_edit(g.pv[g.sel], true)
                : art_select(g.pv[g.sel])))
        mode = FAIL;
      if (valid_pv && mode == EDIT_SELECT &&
          (old != EDIT_SELECT || ps != g.sel))
        g.edit_has_custom = edit_chart_exists("sdmc:/diva3ds", g.pv[g.sel]);
      if (old == EDIT_SELECT &&
          (mode == NOTES || mode == PV_START || mode == CONFIRM)) {
        if (!load_edit_chart(&g, root, "sdmc:/diva3ds", true))
          g.chart.count = 0;
      } else if (mode == PV_START && old != PV_START) {
        if (g.edit_active)
          game_reset_play_state(&g);
        else if (!load_chart(&g, root))
          g.chart.count = 0;
      }
      if (mode == NOTES)
        dsc_state_at(&g.chart, g.edit_cursor_us, &g.pv_state);
      if (mode == ROOM_INSIDE && g.room_play && g.room_track >= 0 && g.room_track < g.songs && track == 10000 + g.pv[g.room_track] &&
          preview_th && (done || error))
        room_finished(&g,error);
      int want = mode==ROOM_INSIDE && g.room_asleep ? 0 :
                 (mode == HELP_SELECT && g.return_from_module == RESULT) ? 0
                 : (mode == NOTES && g.edit_playing && valid_pv)
                     ? (10000 + g.pv[g.sel])
                 : mode == ROOM_INSIDE
                     ? (g.room_play && g.room_track >= 0 && g.room_track < g.songs
                            ? 10000 + g.pv[g.room_track] : -5)
                 : mode == ONBOARD && g.lesson ? 97
                 : mode == ONBOARD || mode == PV_START || !front_mode(mode) ? 0
                 : mode == TITLE || mode == DATA_INFO    ? -1
                 : mode == RECORDS || mode == RECORDS_SUB || mode == DETAILS
                     ? -4
                 : mode == SHOP                          ? -6
                 : mode == EDIT || mode == EDIT_SELECT || mode == NOTES ? -7
                 : (valid_pv && (mode == MENU || mode == MENU_DIFF ||
                                 mode == CONFIRM || mode == HELP_SELECT))
                     ? ((g.preview_muted || (mode==MENU && g.locked_row)) ? 0 : g.pv[g.sel])
                     : -2;
      // Ramp the old channel down across menu frames before clearing the queue.
      uint64_t now_preview = osGetTime();
      if (preview_th && !done && !error && track != 0 && track < 10000 &&
          want > 0 && want < 10000 && track != want) {
        if (!fade_start) fade_start = now_preview;
        uint64_t elapsed = now_preview - fade_start;
        float level = elapsed >= 65 ? 0.f :
            (1.f - (float)elapsed / 65.f) * (track > 0 ? g.save.pv_bgm_vol : g.save.sys_bgm_vol) * .01f;
        float mix[12] = {level, level};
        ndspChnSetMix(0, mix);
        if (elapsed < 75) want = track;
      } else if (fade_start && track == want) {
        apply_mix_volumes(&g.save, track > 0);
        fade_start = 0;
      }
      if (track != want || (preview_th && (done || error))) {
        fade_start = 0;
        stop_preview(&preview_th);
        preview_idle_ms = osGetTime();
        preview_tried = false;
        track = want;
      }
      if (dsp && pcm && want && !preview_th && !preview_tried &&
          (want < 0 || want >= 10000 || osGetTime() - preview_idle_ms >= 350)) {
        if (dsp)
          apply_mix_volumes(&g.save, want > 0);
        preview_th = (want >= 10000)
                         ? start_edit_stream(want - 10000, mode == ROOM_INSIDE ? 0 : g.edit_cursor_us)
                         : start_preview(want);
        preview_tried = true;
        if (!preview_th && mode == ROOM_INSIDE) g.room_play = false;
        if (test && log) {
          fprintf(log, "menu=%d bgm=%d active=%d\n", mode, want,
                  preview_th != NULL);
          fflush(log);
        }
      }
      if (mode == PREPARE) {
        prepare_target = PV_START;
        if (!valid_pv || !art_prepare(g.pv[g.sel])) {
          stop_preview(&preview_th);
          mode = FAIL;
        }
        load_time = osGetTime();
        fade_start_ms = 0; /* Keep loading artwork crisp, no white washout */
      } else if (!test &&
                 ((old != HOME && mode == HOME) ||
                  (old == HOME && mode != HOME && mode != FAIL &&
                   mode != TITLE))) {
        prepare_target = mode;
        art_prepare((int)(load_idx++ % 32u));
        mode = PREPARE;
        load_time = osGetTime();
        fade_start_ms = 0; /* Fix 2: crisp visible loading screen */
      }
    } else if (mode == PREPARE) {
      t = (int)(osGetTime() - load_time);
      if (t >= 800 || test) {
        mode = prepare_target;
        prepare_target = PV_START;
        fade_start_ms = osGetTime();
        fade_is_white = true;
      }
    } else if (mode == LOADING) {
      t = (int)(osGetTime() - load_time);
      {
        const char *mod = (g.mod_sel > 0 && g.mod_sel <= g.module_count &&
                           g.mod_sel <= 192)
                              ? g.modules[g.mod_sel - 1]
                              : NULL;
        art_free_edit();
        if (voice_pcm) {
          retire_pcm(4, &voice_pcm);
        } else if (dsp) {
          ndspChnWaveBufClear(4);
        }
        if (gpu && !renderer_set_pv(root, g.pv[g.sel], mod, log)) {
          software_fallback();
          gpu = false;
        }
        const char *actual = gpu ? renderer_module() : mod;
        snprintf(song_module, sizeof song_module, "%.15s",
                 actual ? actual : "");
        if (dsp)
        apply_mix_volumes(&g.save, true);
      th = start_song();
        mode = th ? PLAY : FAIL;
        frames = renders = 0;
        last_t = 0;
        begin = osGetTime();
      }
    } else if (mode == PLAY) {
      t = game_effective_time(&g,
                              (int)song_time_us(played) + g.chart.start * 10);
      last_t = t;
      if (g.watch_mode) {
        dsc_state_at(&g.chart, t, &g.pv_state);
        frames++;
        if (done || error || raw || down) {
          finish_song(th);
          th = NULL;
          paused = false;
          g.watch_mode = false;
          if (error) {
            mode = FAIL;
          } else {
            if (g.edit_active) {
              mode = g.edit_return_mode;
              if (mode == EDIT_SELECT)
                g.edit_active = false;
            } else {
              g.sel = career_step(&g, 0);
              mode = MENU;
            }
            preview_idle_ms = osGetTime();
            preview_tried = false;
          }
        }
      } else if (start_hit) {
        paused = true;
        g.pause_sel = 0;
        mode = PAUSED;
        play_sfx(SFX_POPUP);
      } else {
        unsigned game_down = down & 0x3FFu, game_up = up & 0x3FFu,
                 game_held = held & 0x3FFu;
        if (test && autoplay && g.next < g.chart.count) {
          Note n = g.chart.notes[g.next];
          unsigned k = 1 << (n.kind % 4);
          if (n.kind >= 4 && n.kind < 8)
            k |= k << 4;
          game_held = g.held;
          game_down = game_up = 0;
          if (t >= n.hit) {
            if (n.release) {
              game_up = k;
              game_held = 0;
            } else
              game_held = game_down = k;
          }
        }
        judging = true;
        judge_input(t, game_down, game_up, game_held, test && autoplay);
        frames++;
        bool failed_now = (!g.save.no_fail && g.life == 0);
        if (log && (done || error || failed_now)) {
          fprintf(log,
                  "pv=%d frames=%u renders=%u elapsed_ms=%llu played=%u und=%u "
                  "notes=%u/%u "
                  "cool=%u life=%u done=%d failed=%d error=%d\n",
                  g.pv[g.sel], frames, renders,
                  (unsigned long long)(osGetTime() - begin), (unsigned)played,
                  (unsigned)und, g.next, g.chart.count, g.grades[0], g.life,
                  (int)done, (int)failed_now, (int)error);
          fflush(log);
        }
        if (done || error || failed_now || (raw & KEY_SELECT)) {
          finish_song(th);
          th = NULL;
          paused = false;
          if (error) {
            mode = FAIL;
          } else if (failed_now || done) {
            if (!failed_now) {
              if (g.next < g.chart.count && g.chart.notes[g.next].release &&
                  (g.held & (1u << (g.chart.notes[g.next].kind % 4))) &&
                  t >= g.chart.notes[g.next].hit - 130000) {
                unsigned rk = 1u << (g.chart.notes[g.next].kind % 4);
                judge(&g, t, 0, rk | (rk << 4), 0);
              }
              if (g.next < g.chart.count &&
                  t > g.chart.notes[g.next].hit + 130000)
                judge(&g, t, 0, 0, g.held | (g.held << 4));
            }
            result_begin(&g, failed_now || (!g.save.no_fail && !g.life));
            if (!g.failed && !g.edit_active) {
              g.new_record = save_update(
                  &g.save, g.sel, g.diff, g.score, (uint16_t)g.best,
                  (uint16_t)clear_rate_x100(&g), (uint8_t)g.result_rank);
              game_unlock_after_song(&g);
            }
            if (!test && !g.edit_active && g.save.autosave)
              save_store(&g.save, profile_path(g.profile));
            ending_start_ms = osGetTime();
            fade_is_white = false;
            mode = ENDING;
          } else {
            if (g.edit_active) {
              mode = g.edit_return_mode;
              if (mode == EDIT_SELECT)
                g.edit_active = false;
            } else {
              mode = g.from_tutorial ? RHYTHM : MENU;
              if (mode == MENU)
                g.sel = career_step(&g, 0);
              g.from_tutorial = false;
            }
            preview_idle_ms = osGetTime();
            preview_tried = false;
          }
        }
      }
    } else if (mode == ENDING) {
      uint64_t el = osGetTime() - ending_start_ms;
      if (el >= 1000u) {
        g.result_ms = 0;
        g.result_skip = false;
        g.result_voice_played = false;
        g.result_sel = g.failed ? 1 : 0;
        if (gpu && !renderer_set_pv(root, g.failed ? -11 : -10,
                                    song_module[0] ? song_module : NULL, log)) {
          software_fallback();
          gpu = false;
        }
        result_start_ms = osGetTime();
        last_tick_bucket = 0;
        stamp_played = false;
        mode = RESULT;
        if (log) {
          fprintf(log, "result enter rank=%u failed=%d p1_ms=%u\n",
                  g.result_rank, (int)g.failed, g.result_phase1_ms);
          fflush(log);
        }
      }
    } else if (mode == PAUSED) {
      if (down & 16) {
        g.pause_sel = (g.pause_sel + 2) % 3;
        play_sfx(SFX_MOVE);
      } else if (down & 64) {
        g.pause_sel = (g.pause_sel + 1) % 3;
        play_sfx(SFX_MOVE);
      }
      if (adjust_options(&g, !!(down & 32), !!(down & 128), false)) {
        if (!test)
          save_store(&g.save, profile_path(g.profile));
        play_sfx(SFX_MOVE);
      }
      if ((down & 4) || start_hit) {
        paused = false;
        mode = PLAY;
        play_sfx(SFX_OK);
      } else if (down & 2) {
        if (g.pause_sel == 0) {
          paused = false;
          mode = PLAY;
          play_sfx(SFX_OK);
        } else if (g.pause_sel == 1) {
          play_sfx(SFX_OK);
          finish_song(th);
          th = NULL;
          paused = false;
          if (dsp)
        apply_mix_volumes(&g.save, true);
      th = start_song();
          mode = th ? PLAY : FAIL;
          frames = renders = 0;
          last_t = 0;
          begin = osGetTime();
        } else {
          play_sfx(SFX_CANCEL);
          finish_song(th);
          th = NULL;
          paused = false;
          if (g.edit_active) {
            mode = g.edit_return_mode;
            if (mode == EDIT_SELECT)
              g.edit_active = false;
          } else {
            mode = g.from_tutorial ? RHYTHM : MENU;
            if (mode == MENU)
              g.sel = career_step(&g, 0);
            g.from_tutorial = false;
          }
          preview_idle_ms = osGetTime();
          preview_tried = false;
        }
      }
    } else if (mode == RESULT) {
      g.result_ms = (unsigned)(osGetTime() - result_start_ms);
      unsigned walk_ms = g.result_rank == 0u   ? 0u
                         : g.result_rank == 2u ? 300u
                                               : 500u;
      if (!g.result_voice_played && g.result_ms >= 750u + walk_ms) {
        g.result_voice_played = true;
        play_result_voice(module_char_id(song_module), g.result_rank,
                          (unsigned)(osGetTime() & 1u), log);
      }
      unsigned p1 = g.result_phase1_ms ? g.result_phase1_ms : 3000u;
      unsigned t_flash = 750u + p1;
      unsigned t_banner = t_flash + 500u;
      unsigned t_win = t_banner + 1500u;
      unsigned t_count_end = t_win + 1300u;
      unsigned t_stamp = t_count_end + 500u;

      if (!g.result_skip && g.result_ms >= t_win && g.result_ms < t_count_end) {
        unsigned bucket = (g.result_ms - t_win) / 90u;
        if (bucket != last_tick_bucket) {
          last_tick_bucket = bucket;
          play_sfx(SFX_TICK);
        }
      }
      if (!stamp_played && (g.result_skip || g.result_ms >= t_stamp)) {
        stamp_played = true;
        play_sfx(g.result_rank >= 2u ? SFX_CLEAR : SFX_STAMP);
      }
      enum ResultAction action = result_action(&g, down);
      if (g.help_open) {
        if (voice_pcm) {
          retire_pcm(4, &voice_pcm);
        } else if (dsp) {
          ndspChnWaveBufClear(4);
        }
        g.help_open = false;
        g.help_list_sel = 0;
        g.return_from_module = RESULT;
        mode = HELP_SELECT;
        play_sfx(SFX_OK);
      } else if (action == RESULT_MOVE)
        play_sfx(SFX_MOVE);
      else if (action == RESULT_RETRY) {
        if (voice_pcm) {
          retire_pcm(4, &voice_pcm);
        } else if (dsp) {
          ndspChnWaveBufClear(4);
        }
        stop_preview(&preview_th);
        track = 0;
        play_sfx(SFX_OK);
        mode = art_prepare(g.pv[g.sel]) ? LOADING : FAIL;
        load_time = osGetTime();
        fade_start_ms = load_time;
        fade_is_white = true;
      } else if (action == RESULT_BACK) {
        if (voice_pcm) {
          retire_pcm(4, &voice_pcm);
        } else if (dsp) {
          ndspChnWaveBufClear(4);
        }
        stop_preview(&preview_th);
        track = 0;
        play_sfx(SFX_OK);
        if (g.edit_active) {
          mode = g.edit_return_mode;
          if (mode == EDIT_SELECT)
            g.edit_active = false;
        } else {
          mode = g.from_tutorial ? RHYTHM : MENU;
          if (mode == MENU)
            g.sel = career_step(&g, 0);
          g.from_tutorial = false;
        }
        preview_idle_ms = osGetTime();
        preview_tried = false;
        fade_start_ms = osGetTime();
        fade_is_white = true;
      }
    }
    if (mode == FAIL && log) {
      fputs("FAIL error=1\n", log);
      fclose(log);
      log = NULL;
    }
    if (mode != TITLE)
      title_animation = 0;
    else if (!title_animation)
      title_animation = osGetTime();
    if (mode!=ROOM_INSIDE && room_begin) {
      room_begin=0;
      home_yaw=home_zoom=0.f;
    }
    bool front = front_mode(mode);
    static const int tv_pv[5] = {-2, -4, -3, -6, -5};
    int cur_tv = tv_pv[title_variant % 5u];
    bool use_title_scene = (mode == TITLE || mode == DATA_INFO);
    bool keep_result_scene = (mode == HELP_SELECT && g.return_from_module == RESULT);
    int desired_mod = g.mod_sel;
    if (mode == MODULE_LIST) {
      if (g.mod_sel != pending_mod_sel) {
        pending_mod_sel = g.mod_sel;
        mod_debounce_ms = now_tick_ms;
      }
      if (now_tick_ms - mod_debounce_ms < 250u) {
        const char *cur_m = renderer_module();
        desired_mod = -1;
        if (cur_m) {
          for (int mi = 0; mi < g.module_count; mi++)
            if (!strcmp(g.modules[mi], cur_m)) {
              desired_mod = mi + 1;
              break;
            }
        }
      }
    } else {
      pending_mod_sel = g.mod_sel;
      mod_debounce_ms = 0;
    }
    int target_scene = g.intro_ms ? -7 : use_title_scene ? cur_tv
                       : (mode == NOTES && g.sel >= 0 && g.sel < g.songs)
                           ? g.pv[g.sel]
                           : -1;
    static int failed_room_scene;
    if (mode == ROOM_INSIDE) {
      unsigned ch = g.room_sel % SHOP_ROOMS;
      unsigned local = g.save.char_mod[ch];
      if (local >= shop_char_cnt[ch]) local = 0;
      desired_mod = 1 + shop_char_start[ch] + local;
      int room_id = ROOM_SCENE_BASE - g.save.room_theme[ch];
      if (is_room_scene(room_id) && room_id != failed_room_scene)
        target_scene = room_id;
    } else {
      failed_room_scene = 0;
    }
    const char *scene_mod =
        use_title_scene
            ? NULL
            : ((desired_mod > 0 && desired_mod <= g.module_count &&
                desired_mod <= 192)
                   ? g.modules[desired_mod - 1]
                   : NULL);
    if (front && gpu && mode != ONBOARD && !keep_result_scene &&
        desired_mod >= 0 &&
        !renderer_set_pv(root, target_scene, scene_mod, log)) {
      if (is_room_scene(target_scene) && renderer_set_pv(root, -1, scene_mod, log)) {
        failed_room_scene = target_scene;
      } else if (g.intro_ms && renderer_set_pv(root, -1, scene_mod, log)) {
        g.intro_ms=0;
      } else {
        software_fallback();
        gpu=false;
      }
    }
    if (!gpu) g.intro_ms=0;
    bool use_gpu =
        gpu && ((front && mode != PV_START && mode != ONBOARD) ||
                mode == PLAY || mode == PAUSED || mode == RESULT ||
                mode == DEMO || mode == ENDING);

    if (gpu) {
      int fa = 0;
      bool fw = fade_is_white;
      if (mode == ENDING) {
        uint64_t el = osGetTime() - ending_start_ms;
        fa = el < 750u ? (int)(el * 255u / 750u) : 255;
        fw = false;
      } else if (mode == RESULT) {
        unsigned p1 = g.result_phase1_ms ? g.result_phase1_ms : 3000u;
        unsigned t_flash = 750u + p1;
        if (g.result_ms < 750u) {
          fa = (int)((750u - g.result_ms) * 255u / 750u);
          fw = false;
        } else if (g.result_ms >= t_flash && g.result_ms < t_flash + 250u) {
          fa = (int)((g.result_ms - t_flash) * 255u / 250u);
          fw = true;
        } else if (g.result_ms >= t_flash + 250u &&
                   g.result_ms < t_flash + 500u) {
          fa = (int)((t_flash + 500u - g.result_ms) * 255u / 250u);
          fw = true;
        }
      } else {
        uint64_t f_el = osGetTime() - fade_start_ms;
        if (fade_start_ms && f_el < 350u)
          fa = (int)((350u - f_el) * 255u / 350u);
      }
      unsigned t_win_ov =
          750u + (g.result_phase1_ms ? g.result_phase1_ms : 3000u) + 2000u;
      if (teleport_start) {
        unsigned ms=osGetTime()-teleport_start;
        fw=ms>=ENTRY_DIM_MS;
        fa=!fw ? 184-(int)ms*184/ENTRY_DIM_MS :
            ms<=TELEPORT_MS-100 ? 0 : ms>=TELEPORT_MS ? 255 :
            (int)(ms-(TELEPORT_MS-100))*255/100;
      }
      renderer_set_entry(teleport_start ? (unsigned)(osGetTime()-teleport_start) : 0);
      renderer_set_fade(fa, fw);
      renderer_set_result_rank(g.result_rank);
      renderer_set_home_cam(
          (mode == HOME || mode == MODULE || mode == MODULE_LIST ||
           mode == ROOM || mode == ROOM_INSIDE)
              ? home_yaw
              : 0.0f,
          (mode == HOME || mode == MODULE || mode == MODULE_LIST ||
           mode == ROOM || mode == ROOM_INSIDE)
              ? home_zoom
              : 0.0f);
      renderer_set_hide_char(mode == SHOP || mode == DATA_INFO ||
                             mode == HELP_SELECT);
      renderer_set_pose(use_title_scene  ? 1
                        : mode == RESULT ? (g.failed ? 3 : 2)
                                         : 0);
      bool dim_bg = ((mode == CONFIRM && !teleport_start) || mode == OPTIONS || mode == DETAILS ||
                     (mode == NOTES && g.popup_kind != POPUP_NONE) ||
                     mode == DATA_INFO || mode == LINK_MENU || mode == EXTRA);
      renderer_set_overlay_mode(dim_bg ? 1
                                : (mode == RESULT && g.result_ms >= t_win_ov)
                                    ? 2
                                    : 0);
    }
    const u64 period = SYSCLOCK_ARM11 / (g.fps60?60:30);
    // Latch input and timer invalidations before skipping a render slot.
    static bool pending_ui, pending_bottom;
    pending_ui |= down || up || raw || ui_timer_expired;
    pending_bottom |= shop_timer_expired;
    if (mode == PLAY || mode == DEMO || front || mode == RESULT) {
      u64 now=svcGetSystemTick();
      if (render_due && now+period/4<render_due) {
        if (mode==PLAY && !g.watch_mode) {
          // Judge between frames. Keep NDSP as the only source of song time.
          svcSleepThread(4000000);
        } else gspWaitForVBlank();
        continue;
      }
      if (!render_due || now>render_due+period/2) render_due=now;
    } else render_due=0;
    u64 draw_start = test && mode == PLAY ? svcGetSystemTick() : 0;
    if (mode == PLAY)
      renders++;
    static int shown = -1;
    if (mode==ROOM_INSIDE && preview_th && track>=10000)
      paused = g.room_paused && g.room_play;
    static unsigned last_anim_bucket = 0;
    static unsigned bot_refresh = 0;
    static bool top_dirty = false;
    bool anim_marquee = (mode == HOME || mode == MODULE || mode == MODULE_LIST ||
                         (mode == MENU && !g.locked_row) || mode == MENU_DIFF ||
                         (mode == NOTES && g.edit_playing));
    unsigned cur_bucket = (mode == TITLE || mode == DEMO)
                              ? (unsigned)(osGetTime() / 450u)
                              : (unsigned)(osGetTime() / 33u);
    static u64 room_last_tick;
    if (mode==ROOM_INSIDE && osGetTime()/1000 != room_last_tick) {
      room_last_tick=osGetTime()/1000;
      top_dirty=true;
      bot_refresh=2;
    }
    bool anim_tick =
        ((anim_marquee || mode == TITLE || mode == DEMO || mode == PV_START) &&
         cur_bucket != last_anim_bucket);
    if (anim_tick)
      last_anim_bucket = cur_bucket;
    bool result_anim = (mode == RESULT && !g.result_skip &&
                        g.result_ms >= (g.result_phase1_ms ? g.result_phase1_ms : 3000u) + 750u &&
                        g.result_ms <= (g.result_phase1_ms ? g.result_phase1_ms : 3000u) + 4600u);
    bool controls_only=false;
    static bool entry_shown;
    if (shown != mode || entry_shown != !!teleport_start) {
      entry_shown=!!teleport_start;
      top_dirty = true;
      bot_refresh = 2;
    } else if ((!front && mode!=PAUSED) || !use_gpu || pending_ui || result_anim) {
      top_dirty = true;
      if ((mode != PLAY && mode != DEMO) || pending_bottom)
        bot_refresh = 2;
    } else if (anim_tick) {
      controls_only = !top_dirty && !bot_refresh && use_gpu && !g.intro_ms &&
        !g.popup_kind && !g.locked_row && (mode==HOME || mode==MENU || mode==MENU_DIFF);
      top_dirty = true;
    }
    pending_ui=pending_bottom=false;
    shown = mode;
    bool dirty = top_dirty;
    if (controls_only) {
      art_refresh_controls(overlay,&g,mode,(unsigned)t);
      top_dirty=false;
    } else if (dirty || bot_refresh > 0) {
      uint16_t *top_fb =
          gpu ? overlay
              : (uint16_t *)gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
      uint16_t *bot_fb =
          (uint16_t *)gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
      g.entry_ms=teleport_start ? 1+(unsigned)(osGetTime()-teleport_start) : 0;
      draw(&g, teleport_start ? MENU : mode, t, top_fb, bottom_image, held);

      g.entry_ms=0;
      if (mode == BOOT)
        art_boot(top_fb, root, boot_step, boot_alpha);
      int bx0 = 0, bx1 = 0;
      if (ui_bottom_dirty(&bx0, &bx1))
        bot_refresh = 2;
      if (bot_refresh > 0) {
        memcpy(bot_fb, bottom_image, sizeof bottom_image);
        if (gpu)
          GSPGPU_FlushDataCache(bot_fb, sizeof bottom_image);
        else
          gfxFlushBuffers();
      } else if (!gpu) {
        gfxFlushBuffers();
      }
      top_dirty = false;
    }
    u64 draw_end = draw_start ? svcGetSystemTick() : 0;
    // Catch taps during HUD composition before submitting the scene.
    if (judging && mode == PLAY && use_gpu && !done && !error) {
      hidScanInput(); /* mid-frame */
      unsigned pulse, edges;
      unsigned current = buttons(PLAY, &pulse, &edges);
      unsigned pressed = (current & ~prev) | pulse | edges;
      unsigned released = prev & ~current;
      prev = current;
      deferred_start = hidKeysDown() & KEY_START;
      if (pressed & UI_KEY_START)
        deferred_start = KEY_START;
      if (!deferred_start && !(test && autoplay) && (((pressed | released) & 0x3ffu) || (touch.ready && (touch.count || physical_up || physical_down)))) {
        int at = game_effective_time(&g, (int)song_time_us(played) + g.chart.start * 10);
        judge_input(at, pressed & 0x3ffu, released & 0x3ffu, current & 0x3ffu, false);
      }
    }
    bool rendered = true;
    if (use_gpu && (mode != PAUSED || dirty)) {
      rendered = renderer_draw(
          g.intro_ms ? (INTRO_MS - g.intro_ms) * .001f
          : mode == TITLE    ? (osGetTime() - title_animation) * .001f
          : mode == RESULT ? (g.result_ms > 750 ? g.result_ms - 750 : 0) * .001f
          : mode == NOTES  ? g.edit_cursor_us * .000001f
          : mode==ROOM_INSIDE ? (room_begin ? (osGetTime()-room_begin)*.001f : 0.f)
          : front          ? (osGetTime() % 600000) * .001f
                           : t * .000001f,
          (mode == NOTES || (!front && mode != RESULT)) ? &g.pv_state : NULL,
          overlay, controls_only ? HUD_CONTROLS : dirty ? HUD_FULL : HUD_CLEAN);
      if (!rendered) {
        top_dirty = dirty;
        svcSleepThread(1000000);
      } else {
        if (bot_refresh > 0) {
          gfxScreenSwapBuffers(GFX_BOTTOM, false);
          bot_refresh--;
        }
        if (render_due)
          render_due += period;
      }
    } else if (use_gpu && mode == PAUSED) {
      if (bot_refresh > 0) {
        gfxScreenSwapBuffers(GFX_BOTTOM, false);
        bot_refresh--;
      }
    } else if (gpu) {
      renderer_draw_2d(overlay, dirty);
      if (render_due) render_due+=period;
      if (bot_refresh > 0) {
        gfxScreenSwapBuffers(GFX_BOTTOM, false);
        bot_refresh--;
      }
    } else {
      gfxSwapBuffers();
      gspWaitForVBlank();
      if (render_due) render_due+=period;
      bot_refresh = 0;
    }
    if (mode==PAUSED && use_gpu) gspWaitForVBlank();
    if (draw_start && log) {
      ui_ticks += draw_end - draw_start;
      scene_ticks += svcGetSystemTick() - draw_end;
      if (++samples == 60) {
        fprintf(log, "profile ui_us=%llu scene_sync_us=%llu\n",
                ui_ticks * 1000000 / (60ull * SYSCLOCK_ARM11),
                scene_ticks * 1000000 / (60ull * SYSCLOCK_ARM11));
        samples = 0;
        ui_ticks = scene_ticks = 0;
      }
    }
  }
  stop = true;
  paused = false;
  stop_preview(&preview_th);
  if (th)
    finish_song(th);
  movie_close(movie);
  if (gpu)
    renderer_close();
  art_close();
  if (log)
    fclose(log);
  if (dsp) {
    ndspChnWaveBufClear(1);
    ndspChnWaveBufClear(2);
    ndspChnWaveBufClear(4);
    ndspExit();
  }
  for (int i = 0; i < SFX_COUNT; i++)
    if (sfx_pcm[i])
      linearFree(sfx_pcm[i]);
  if (rogo_pcm)
    linearFree(rogo_pcm);
  if (voice_pcm)
    linearFree(voice_pcm);
  audio_free_sfx(&audio);
  if (pcm)
    linearFree(pcm);
  gfxExit();
  return 0;
}
#endif
