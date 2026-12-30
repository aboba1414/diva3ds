#include "audio/audio_engine.h"
#include "render/art.h"
#include "video/movie.h"
#include <SDL.h>
#include <stdatomic.h>
static Audio a;
static Movie *movie;
static int16_t ring[DEPTH][2 * BLOCK];
static unsigned sizes[DEPTH], total;
static atomic_uint rd, wr, played, und;
static atomic_bool trigger;
// Producer owns the decoder. Publish a slot only after its PCM is complete.
static void fill(void) {
  while (wr - rd < DEPTH && (a.preview_mode || a.music.position < total) &&
         !a.music.failed) {
    unsigned i = wr % DEPTH;
    sizes[i] = audio_pull(&a, ring[i]);
    if (!sizes[i] || a.music.failed) {
      a.music.failed = true;
      break;
    }
    wr++;
  }
}
static unsigned previous, hit = RATE;
static void callback(void *unused, Uint8 *dst, int bytes) {
  (void)unused;

  if (movie) {
    movie_audio(movie, dst, bytes);
    return;
  }
  memset(dst, 0, bytes);
  played += previous;
  previous = 0;
  if (rd == wr) {
    if (played < total)
      und++;
    return;
  }
  unsigned i = rd % DEPTH;
  previous = sizes[i];
  memcpy(dst, ring[i], 4 * previous);
  if (atomic_exchange(&trigger, false))
    hit = 0;
  mix_hit(&a, (int16_t *)dst, previous, &hit);
  rd++;
}
static void le(FILE *f, unsigned n, int bytes) {
  while (bytes--) {
    fputc(n & 255, f);
    n >>= 8;
  }
}
static int scan(const char *path) {
  FILE *f = path ? fopen(path, "wb") : NULL;
  if (path && !f)
    return 1;
  if (f) {
    fputs("RIFF", f);
    le(f, 36 + total * 4, 4);
    fputs("WAVEfmt ", f);
    le(f, 16, 4);
    le(f, 1, 2);
    le(f, 2, 2);
    le(f, RATE, 4);
    le(f, RATE * 4, 4);
    le(f, 4, 2);
    le(f, 16, 2);
    fputs("data", f);
    le(f, total * 4, 4);
  }
  int peak = 0;
  double energy = 0;
  unsigned n;
  while ((n = audio_pull(&a, ring[0]))) {
    for (unsigned i = 0; i < 2 * n; i++) {
      int v = ring[0][i];
      if (abs(v) > peak)
        peak = abs(v);
      energy += v * v;
    }
    if (f && fwrite(ring[0], 4, n, f) != n) {
      fclose(f);
      return 1;
    }
  }
  if (f && fclose(f))
    return 1;
  printf("BGM frames=%u peak=%d mean_square=%.1f\n", a.music.position, peak,
         energy / (2. * total));
  return a.music.failed || peak >= 32767 || energy == 0 ||
         a.music.position != total;
}
static int play(void) {
  if (SDL_Init(SDL_INIT_AUDIO | SDL_INIT_VIDEO))
    return 1;
  SDL_Window *w = SDL_CreateWindow("DIVA3DS", SDL_WINDOWPOS_CENTERED,
                                   SDL_WINDOWPOS_CENTERED, 520, 90, 0);
  SDL_AudioSpec spec = {.freq = RATE,
                        .format = AUDIO_S16LSB,
                        .channels = 2,
                        .samples = BLOCK,
                        .callback = callback},
                got;
  SDL_AudioDeviceID dev = SDL_OpenAudioDevice(NULL, 0, &spec, &got, 0);
  if (!w || !dev || got.samples != BLOCK) {
    fprintf(stderr, "%s\n", SDL_GetError());
    SDL_Quit();
    return 1;
  }
  fill();
  SDL_PauseAudioDevice(dev, 0);
  bool quit = false;
  while (!quit && played < total && !a.music.failed) {
    fill();
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT ||
          (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE))
        quit = true;
      if (e.type == SDL_KEYDOWN && !e.key.repeat && e.key.keysym.sym == SDLK_a)
        trigger = true;
    }
    char title[128];
    snprintf(title, sizeof title,
             "BGM_PV_67   %llu ms   A hit   Esc exit   underruns %u",
             (unsigned long long)song_time_us(played) / 1000, und);
    SDL_SetWindowTitle(w, title);
    SDL_Delay(8);
  }
  SDL_CloseAudioDevice(dev);
  SDL_DestroyWindow(w);
  SDL_Quit();
  printf("played=%u und=%u\n", played, und);
  return und || a.music.failed;
}
#include "render/ui.h"
static Game g;
static uint16_t top[400 * 240], bottom[320 * 240];
static unsigned input(int mode) {
  static const SDL_Scancode codes[] = {
      SDL_SCANCODE_X,  SDL_SCANCODE_A,     SDL_SCANCODE_B,    SDL_SCANCODE_Y,
      SDL_SCANCODE_UP, SDL_SCANCODE_RIGHT, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT,
      SDL_SCANCODE_Q,  SDL_SCANCODE_E};
  const Uint8 *state = SDL_GetKeyboardState(NULL);
  unsigned keys = 0;
  for (int i = 0; i < 10; i++)
    if (state[codes[i]])
      keys |= 1u << i;
  int x, y;
  if (mode == PLAY && SDL_GetMouseState(&x, &y) & SDL_BUTTON_LMASK && x >= 40 &&
      x < 360 && y >= 240 && y < 480)
    keys |= ui_touch(mode, x - 40, y - 240);
  return keys;
}
static int game(const char *root, bool test) {
  if (!catalog(&g, root) || SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO))
    return 1;
  const char *video_path="video.cfg";
  bool loaded_save = save_load(&g.save, profile_path(g.profile));
  g.has_save = loaded_save;
  video_load(&g,video_path);

  unsigned saved_graphics=g.graphics;
  bool saved_fps=g.fps60;
  audio_load_sfx(&a, root);
  SDL_Window *w = SDL_CreateWindow("DIVA3DS    /    X A B Y   +   arrows",
                                   SDL_WINDOWPOS_CENTERED,
                                   SDL_WINDOWPOS_CENTERED, 400, 480, 0);
  SDL_Surface *screen = w ? SDL_GetWindowSurface(w) : NULL;
  SDL_Surface *buf =
      SDL_CreateRGBSurfaceWithFormat(0, 400, 480, 16, SDL_PIXELFORMAT_RGB565);
  SDL_AudioSpec spec = {.freq = RATE,
                        .format = AUDIO_S16LSB,
                        .channels = 2,
                        .samples = BLOCK,
                        .callback = callback},
                got;
  SDL_AudioDeviceID dev = SDL_OpenAudioDevice(NULL, 0, &spec, &got, 0);
  if (!screen || !buf || !dev || got.samples != BLOCK) {
    fprintf(stderr, "%s\n", SDL_GetError());
    audio_free_sfx(&a);
    SDL_Quit();
    return 1;
  }
  g.test_catalog=test;
  int mode = art_init(root) ? (test ? TITLE : BOOT) : FAIL;
  int boot_step = 0, boot_alpha = 255;
  uint64_t title_since = 0;
  uint64_t boot_start = SDL_GetTicks64();
  bool quit = false, opened = false;
  int track = 0, hit_se_loaded = 1;
  uint64_t since = 0;
  uint64_t load_time = 0, result_start = 0;
  int prepare_target = PV_START;
  unsigned load_idx = 0;
  uint64_t shop_tick_ms = SDL_GetTicks64();
  unsigned prev = 0, frame = 0;
  int last_t = 0;
  while (!quit) {
    SDL_Event e;
    bool start = false, cancel = false, toggle_nf = false;
    unsigned click = 0;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT)
        click |= ui_touch(g.lesson ? PLAY : mode, e.button.x - 40, e.button.y - 240);
      if (e.type == SDL_QUIT)
        quit = true;
      if (e.type == SDL_KEYDOWN && !e.key.repeat) {
        if (e.key.keysym.sym == SDLK_ESCAPE || e.key.keysym.sym == SDLK_p)
          cancel = true;
        if (e.key.keysym.sym == SDLK_RETURN)
          start = true;
        if (e.key.keysym.sym == SDLK_TAB)
          toggle_nf = true;
      }
    }
    unsigned held = input(g.lesson ? PLAY : mode) | (mode == PLAY ? click : 0);
    unsigned down = (held & ~prev) | (mode == PLAY ? 0 : click),
             up = prev & ~held;
    prev = held;
    bool start_hit = start || (down & UI_KEY_START);
    uint64_t now_tick = SDL_GetTicks64();
    unsigned dt_ms = (unsigned)(now_tick - shop_tick_ms);
    if (mode == SHOP && (g.shop_sub == 1 || g.shop_sub == 3)) {
      if (dt_ms < 500u)
        g.shop_msg_ms += dt_ms;
      if (g.shop_msg_ms >= 1000u) {
        g.shop_sub = 0;
        g.shop_msg_ms = 0;
      }
    } else
      g.shop_msg_ms = 0;
    if (g.edit_msg_ms > 0 && dt_ms < 500u) {
      if (g.edit_msg_ms <= dt_ms) {
        g.edit_msg_ms = 0;
        g.edit_msg[0] = '\0';
      } else {
        g.edit_msg_ms -= dt_ms;
      }
    }
    shop_tick_ms = now_tick;
    int t = last_t;
    if (mode != TITLE || down || start_hit || cancel || g.title_menu)
      title_since = SDL_GetTicks64();
    if (mode == NOTICE) {
      if (down & 2 || start_hit) {
        mode = TITLE;
        title_since = SDL_GetTicks64();
      }
    } else if (mode == OPENING) {
      if (down || start_hit || cancel || !movie_frame(movie, top)) {
        SDL_PauseAudioDevice(dev, 1);
        SDL_LockAudioDevice(dev);
        movie_close(movie);
        movie = NULL;
        SDL_UnlockAudioDevice(dev);
        mode = TITLE;
        title_since = SDL_GetTicks64();
        track = 0;

      } else {
        goto present;
      }
    } else if (!test && mode == TITLE && !g.title_menu &&
               SDL_GetTicks64() - title_since >= 15000) {
      title_since = SDL_GetTicks64();
      if (opened) {
        SDL_PauseAudioDevice(dev, 1);
        SDL_LockAudioDevice(dev);
        cpk_close(&a.sound);
        opened = false;
        SDL_UnlockAudioDevice(dev);
      }
      track = 0;
      SDL_LockAudioDevice(dev);
      movie = movie_open("build/opening.dvf");
      SDL_UnlockAudioDevice(dev);
      if (movie) {
        mode = OPENING;
        SDL_PauseAudioDevice(dev, 0);
        continue;
      }
    } else if (mode == BOOT) {
      uint64_t el = SDL_GetTicks64() - boot_start;
      if (start_hit || cancel)
        boot_step = 4;
      else if ((down & 6) || el >= (boot_step == 0 ? 3950 : 3300)) {
        boot_step++;
        boot_start = SDL_GetTicks64();
        el = 0;
      }
      if (boot_step >= 4) {
        art_boot(NULL, root, -1, 0);
        mode = NOTICE;
        title_since = SDL_GetTicks64();
      } else {
        boot_alpha =
            el<350 ? (int)(el * 255 / 350) : el + 350>(boot_step == 0 ? 3950
                                                                      : 3300)
                ? (int)(((boot_step == 0 ? 3950 : 3300) - el) * 255 / 350)
                : 255;
      }
    } else if (front_mode(mode)) {
      last_t = 0;
      t = (int)(SDL_GetTicks64() % 600000);
      if (mode == TITLE && cancel && !g.title_menu)
        quit = true;
      int off = g.save.audio_offset_ms, nf = g.save.no_fail,
          psp_notes = g.save.psp_notes, lang = g.save.lang, old_as = g.save.autosave, pse = g.hit_se;
      if (test && (frame == 1 || frame == 4 || frame == 7 || frame == 10 ||
                   frame == 13 || frame == 16 || frame == 19)) {
        if (frame == 1)
          g.title_menu = true;
        down = 2;
      }
      int old = mode, ps = g.sel;
      g.practice_keys = held;
      if (g.practice_hold && g.practice_ms < 600)
        g.practice_ms += dt_ms;
      if (mode==ROOM_INSIDE) room_tick(&g,test);
      mode = front_input(&g, mode, down, start_hit,
                         mode == HOME ? false : cancel,
                         mode == HOME ? false : toggle_nf);
      if (old==OPTIONS && (saved_graphics!=g.graphics || saved_fps!=g.fps60)) {

        if (!test && !video_store(&g,video_path))
          perror("video.cfg");
        saved_graphics=g.graphics;
        saved_fps=g.fps60;
      }
      if ((old == SHOP || old == MODULE || old == MODULE_LIST) &&
          mode != SHOP && mode != MODULE && mode != MODULE_LIST)
        art_free_thumb();
      if ((old == EDIT || old == EDIT_SELECT || old == NOTES) &&
          mode != EDIT && mode != EDIT_SELECT && mode != NOTES) {
        g.edit_playing = false;
        art_free_edit();
      }
      if (g.edit_save_req) {
        bool valid_sel = (g.sel >= 0 && g.sel < g.songs);
        bool ok_e = valid_sel &&
                    edit_chart_save("build", g.pv[g.sel], g.diff, &g.chart);
        g.edit_save_req = false;
        if (ok_e) {
          g.edit_dirty = false;
          g.edit_has_custom = true;
          snprintf(g.edit_msg, sizeof g.edit_msg, "SAVED");
          if (g.edit_exit_after_save) {
            g.edit_exit_after_save = false;
            g.edit_active = false;
            g.edit_playing = false;
            mode = EDIT_SELECT;
          }
        } else {
          g.edit_exit_after_save = false;
          snprintf(g.edit_msg, sizeof g.edit_msg, "SAVE FAILED");
        }
        g.edit_msg_ms = 1500u;
      }
      if (g.edit_del_req) {
        bool valid_sel = (g.sel >= 0 && g.sel < g.songs);
        bool ok_d = valid_sel && edit_chart_delete("build", g.pv[g.sel]);
        g.edit_del_req = false;
        if (ok_d) {
          g.edit_has_custom = false;
          snprintf(g.edit_msg, sizeof g.edit_msg, "CUSTOM DELETED");
        } else {
          g.edit_has_custom =
              valid_sel && edit_chart_exists("build", g.pv[g.sel]);
          snprintf(g.edit_msg, sizeof g.edit_msg, "DELETE FAILED");
        }
        g.edit_msg_ms = 1500u;
      }
      if (g.shop_sfx == 1 && !test)
        save_store(&g.save, profile_path(g.profile));
      g.shop_sfx = 0;
      if (g.onboard_action == 1) {
        if (test || save_store(&g.save, profile_path(g.profile))) {
          g.has_save = true;
          mode = HOME;
        } else {
          g.save.autosave = 0;
          g.onboard_step = 10;
          g.onboard_msg = 3;
        }
        g.onboard_action = 0;
      } else if (g.onboard_action == 3) {
        g.onboard_action = 0;
      }
      if (g.manual_save == 2) {
        bool ok_s = test || save_store(&g.save, profile_path(g.profile));
        g.manual_save = ok_s ? 1 : -1;
        g.popup_kind = ok_s ? POPUP_HOME_SAVE_OK : POPUP_HOME_SAVE_FAIL;
      }
      if (pse != g.hit_se && mode == PV_START && g.hit_se != hit_se_loaded) {
        SDL_LockAudioDevice(dev);
        if (audio_load_hit_se(&a, root, g.hit_se))
          hit_se_loaded = g.hit_se;
        SDL_UnlockAudioDevice(dev);
      }
      if (!test && old != ONBOARD && mode != ONBOARD && (off != g.save.audio_offset_ms || nf != g.save.no_fail ||
                    psp_notes != g.save.psp_notes || lang != g.save.lang || old_as != g.save.autosave))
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
        g.edit_has_custom = edit_chart_exists("build", g.pv[g.sel]);
      if (old == EDIT_SELECT &&
          (mode == NOTES || mode == PV_START || mode == CONFIRM)) {
        if (!load_edit_chart(&g, root, "build", true))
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
          opened && (played == total || a.music.failed))
        room_finished(&g,a.music.failed);
      int want = mode==ROOM_INSIDE && g.room_asleep ? 0 :
                 (mode == HELP_SELECT && g.return_from_module == RESULT) ? 0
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
                 : (mode == MENU || mode == MENU_DIFF || mode == CONFIRM ||
                    mode == HELP_SELECT)
                     ? ((g.preview_muted || (mode==MENU && g.locked_row)) ? 0 : g.pv[g.sel])
                     : -2;
      if (track != want ||
          (opened && ((!a.preview_mode && played == total) || a.music.failed))) {
        if (opened) {
          SDL_PauseAudioDevice(dev, 1);
          SDL_LockAudioDevice(dev);
          cpk_close(&a.sound);
          opened = false;
          SDL_UnlockAudioDevice(dev);
        }
        since = SDL_GetTicks64();
        track = want;
      }
      if (want && !opened && (want < 0 || SDL_GetTicks64() - since >= 350)) {
        SDL_LockAudioDevice(dev);
        opened = want >= 10000 ? audio_edit_open(&a, root, want - 10000, 0) : audio_preview(&a, root, want);
        if (opened) {
          total = a.music.frames;
          rd = wr = played = und = previous = 0;
          hit = RATE;
          trigger = false;
          fill();
        }
        SDL_UnlockAudioDevice(dev);
        if (opened)
          SDL_PauseAudioDevice(dev, 0);
        else if (mode == ROOM_INSIDE) g.room_play = false;
      }
      if (opened && mode==ROOM_INSIDE && track>=10000 &&
          (SDL_GetAudioDeviceStatus(dev)==SDL_AUDIO_PAUSED) != g.room_paused)
        SDL_PauseAudioDevice(dev, g.room_paused);
      if (opened)
        fill();
      if (mode == PREPARE) {
        prepare_target = PV_START;
        if (!valid_pv || !art_prepare(g.pv[g.sel])) {
          if (opened) {
            SDL_PauseAudioDevice(dev, 1);
            SDL_LockAudioDevice(dev);
            cpk_close(&a.sound);
            opened = false;
            SDL_UnlockAudioDevice(dev);
          }
          mode = FAIL;
        }
        load_time = SDL_GetTicks64();
      } else if (!test &&
                 ((old != HOME && mode == HOME) ||
                  (old == HOME && mode != HOME && mode != FAIL &&
                   mode != TITLE))) {
        prepare_target = mode;
        art_prepare((int)(load_idx++ % 32u));
        mode = PREPARE;
        load_time = SDL_GetTicks64();
      }
    } else if (mode == PREPARE) {
      t = (int)(SDL_GetTicks64() - load_time);
      if (t >= 800 || test) {
        mode = prepare_target;
        prepare_target = PV_START;
      }
    } else if (mode == LOADING) {
      t = (int)(SDL_GetTicks64() - load_time);
      {
        SDL_LockAudioDevice(dev);
        bool ch_ok = true;
        if (g.edit_active)
          game_reset_play_state(&g);
        else
          ch_ok = load_chart(&g, root);
        opened = ch_ok && audio_song(&a, root, g.pv[g.sel]);
        if (!opened)
          mode = FAIL;
        else {
          total = a.music.frames;
          rd = wr = played = und = previous = 0;
          hit = RATE;
          trigger = false;
          last_t = 0;
          fill();
          mode = PLAY;
        }
        SDL_UnlockAudioDevice(dev);
        if (opened)
          SDL_PauseAudioDevice(dev, 0);
      }
    } else if (mode == PLAY) {
      fill();
      t = game_effective_time(&g,
                              (int)song_time_us(played) + g.chart.start * 10);
      last_t = t;
      if (g.watch_mode) {
        dsc_state_at(&g.chart, t, &g.pv_state);
        if (played == total || a.music.failed || cancel || down || start_hit) {
          SDL_PauseAudioDevice(dev, 1);
          SDL_LockAudioDevice(dev);
          cpk_close(&a.sound);
          opened = false;
          SDL_UnlockAudioDevice(dev);
          g.watch_mode = false;
          if (a.music.failed) {
            mode = FAIL;
          } else if (g.edit_active) {
            mode = g.edit_return_mode;
            if (mode == EDIT_SELECT)
              g.edit_active = false;
          } else {
            g.sel = career_step(&g, 0);
            mode = MENU;
          }
        }
      } else if (cancel || (down & UI_KEY_START)) {
        SDL_PauseAudioDevice(dev, 1);
        g.pause_sel = 0;
        mode = PAUSED;
      } else {
        if (judge(&g, t, down & 0x3FFu, up & 0x3FFu, held & 0x3FFu) &&
            g.hit_se > 0)
          trigger = true;
        bool failed_now = (!g.save.no_fail && g.life == 0);
        if (played == total || a.music.failed || failed_now) {
          SDL_PauseAudioDevice(dev, 1);
          SDL_LockAudioDevice(dev);
          cpk_close(&a.sound);
          opened = false;
          SDL_UnlockAudioDevice(dev);
          if (a.music.failed) {
            mode = FAIL;
          } else {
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
            result_start = SDL_GetTicks64();
            mode = RESULT;
          }
        }
      }
    } else if (mode == PAUSED) {
      if (down & 16)
        g.pause_sel = (g.pause_sel + 2) % 3;
      else if (down & 64)
        g.pause_sel = (g.pause_sel + 1) % 3;
      if (adjust_options(&g, !!(down & 32), !!(down & 128), false) && !test)
        save_store(&g.save, profile_path(g.profile));
      if ((down & 4) || cancel || start_hit) {
        SDL_PauseAudioDevice(dev, 0);
        mode = PLAY;
      } else if (down & 2) {
        if (g.pause_sel == 0) {
          SDL_PauseAudioDevice(dev, 0);
          mode = PLAY;
        } else if (g.pause_sel == 1) {
          SDL_LockAudioDevice(dev);
          cpk_close(&a.sound);
          bool ch_ok = true;
          if (g.edit_active)
            game_reset_play_state(&g);
          else
            ch_ok = load_chart(&g, root);
          opened = ch_ok && audio_song(&a, root, g.pv[g.sel]);
          if (!opened)
            mode = FAIL;
          else {
            total = a.music.frames;
            rd = wr = played = und = previous = 0;
            hit = RATE;
            trigger = false;
            last_t = 0;
            fill();
            mode = PLAY;
          }
          SDL_UnlockAudioDevice(dev);
          if (opened)
            SDL_PauseAudioDevice(dev, 0);
        } else {
          SDL_LockAudioDevice(dev);
          cpk_close(&a.sound);
          opened = false;
          SDL_UnlockAudioDevice(dev);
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
        }
      }
    } else if (mode == RESULT) {
      g.result_ms = (unsigned)(SDL_GetTicks64() - result_start);
      enum ResultAction action = result_action(&g, down | (cancel ? 4 : 0));
      if (g.help_open) {
        g.help_open = false;
        g.help_list_sel = 0;
        g.return_from_module = RESULT;
        mode = HELP_SELECT;
      } else if (action == RESULT_RETRY) {
        mode = art_prepare(g.pv[g.sel]) ? LOADING : FAIL;
        load_time = SDL_GetTicks64();
      } else if (action == RESULT_BACK) {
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
      }
    } else if (cancel)
      quit = true;
    static Uint64 next_draw;
    if (mode == PLAY && !test) {
      Uint64 now = SDL_GetPerformanceCounter();
      if (now < next_draw) {
        SDL_Delay(2);
        continue;
      }
      next_draw = now + SDL_GetPerformanceFrequency() / (g.fps60?60:30);
    }
    draw(&g, mode, t, top, bottom, held);
    if (mode == BOOT)
      art_boot(top, root, boot_step, boot_alpha);
  present:
    for (int y = 0; y < 480; y++) {
      uint16_t *p = (uint16_t *)((Uint8 *)buf->pixels + y * buf->pitch);
      int width = y < 240 ? 400 : 320;
      for (int x = 0; x < width; x++)
        p[x + (400 - width) / 2] =
            (y < 240 ? top : bottom)[x * 240 + 239 - y % 240];
    }
    SDL_BlitSurface(buf, NULL, screen, NULL);
    SDL_UpdateWindowSurface(w);
    SDL_Delay(8);
    frame++;
    if (test && frame == 180)
      quit = true;
  }
  SDL_CloseAudioDevice(dev);
  movie_close(movie);
  movie = NULL;
  if (opened)
    cpk_close(&a.sound);
  audio_free_sfx(&a);
  art_close();
  SDL_FreeSurface(buf);
  SDL_DestroyWindow(w);
  SDL_Quit();
  return mode == FAIL || (test && (!played || und || mode != PLAY));
}
int main(int argc, char **argv) {
  if (argc == 2)
    return game(argv[1], false);
  if (argc == 3 && !strcmp(argv[2], "--game-test"))
    return game(argv[1], true);
  if (argc < 2 || !audio_open(&a, argv[1]))
    return 1;
  total = a.music.frames;
  bool smoke = argc == 3 && !strcmp(argv[2], "--smoke");
  if (smoke) {
    total = 45 * BLOCK;
    trigger = true;
  }
  int rc = smoke                                         ? play()
           : argc == 3 && !strcmp(argv[2], "--headless") ? scan(NULL)
           : argc == 4 && !strcmp(argv[2], "--wav")      ? scan(argv[3])
                                                         : 2;
  cpk_close(&a.sound);
  return rc || (smoke && (played != total || trigger));
}
