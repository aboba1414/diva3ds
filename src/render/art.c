#include "art.h"
#include "game/shop_data.h"
#include "igb.h"
#include "probe.h"
#include "tex.h"
#include "ui.h"
#include <math.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
static Cpk data;
static Texture arrival[4];
static float sweep[4][2];
static Texture thumbs[2], sprite, pv_start_tex, tgt_glow, tgt_ring, tgt_arrow,
    pointer, load_base, line_btn[4];
/* Lazy 2-slot atlas cache: hdr slot = 8 (menu_title_modl), thumb slot = 0..7 */
static Texture lazy_hdr, lazy_thumb;
static int lazy_hdr_id = -1, lazy_thumb_id = -1;
static const CpkEntry *lazy_entries[9];
static const char *const lazy_names[9] = {
    "shop_thum_01.png", "shop_thum_02.png", "shop_thum_03.png",
    "shop_thum_04.png", "mdul_thum_01.png", "mdul_thum_02.png",
    "mdul_thum_03.png", "mdul_thum_04.png", "menu_title_modl.png"};
static uint32_t inv_oa255[256];
static inline unsigned div255(unsigned x) {
  unsigned t = x + 128u;
  return (t + (t >> 8)) >> 8;
}
static inline unsigned blend_oa(unsigned num, unsigned oa, unsigned maxc) {
  unsigned denom = oa * 255u;
  unsigned r =
      (unsigned)(((uint64_t)(num + (denom >> 1)) * inv_oa255[oa]) >> 30);
  return r > maxc ? maxc : r;
}
static Texture lazy_edit[3];
static const char *const edit_atlas_names[3] = {
    "edit_base_03.png", "edit_base_04.png", "edit_back.png"};
void art_free_edit(void) {
  for (int i = 0; i < 3; i++)
    tex_free_heap(&lazy_edit[i]);
}
static Texture *get_edit_atlas(int slot) {
  if (slot < 0 || slot >= 3 || !data.file)
    return NULL;
  if (lazy_edit[slot].pixels)
    return &lazy_edit[slot];
  if (!tex_open_heap(&lazy_edit[slot], &data, edit_atlas_names[slot]))
    return NULL;
  return &lazy_edit[slot];
}
static void note_pos_sc(Note n, float u, float sn, float cs, int *ox, int *oy);
static void init_blend_lut(void) {
  if (inv_oa255[1])
    return;
  inv_oa255[0] = 0u;
  for (unsigned oa = 1u; oa < 256u; oa++) {
    uint64_t denom = (uint64_t)oa * 255u;
    inv_oa255[oa] = (uint32_t)(((1ull << 30) + denom - 1u) / denom);
  }
}
void art_free_thumb(void) {
  if (lazy_hdr.pixels)
    tex_free(&lazy_hdr);
  lazy_hdr_id = -1;
  if (lazy_thumb.pixels)
    tex_free(&lazy_thumb);
  lazy_thumb_id = -1;
}
static Texture *get_lazy_atlas(int id) {
  if (id < 0 || id >= 9 || !data.file)
    return NULL;
  Texture *slot = (id == 8) ? &lazy_hdr : &lazy_thumb;
  int *slot_id = (id == 8) ? &lazy_hdr_id : &lazy_thumb_id;
  if (*slot_id == id && slot->pixels)
    return slot;
  if (slot->pixels)
    tex_free(slot);
  *slot_id = -1;
  if (!tex_open(slot, &data, lazy_names[id]))
    return NULL;
  *slot_id = id;
  return slot;
}
static uint16_t background[400 * 240], loading[400 * 240], title[240 * 44];
static int selected;
uint8_t ui_alpha[400 * 240];
bool ui_alpha_mode;
static uint8_t ov_alpha_active;
static unsigned judge_alpha=255;
extern uint8_t hit_alpha[400 * 240];
/* Pre-baked 28x28 RGBA note/target badges: [kind_group][button] */
/* groups: 0=norm target, 1=hold target, 2=norm fly, 3=double fly, 4=hold fly */
static uint32_t badge_px[6][4][28 * 28];
static bool badges_ready;
static void editor_key(int x,int y,int kind,bool classic);
// Match hud_pack: before the first effect, nonzero RGB565 belongs to
// the opaque HUD. Subsequent layers use the accumulated straight alpha.
static inline unsigned overlay_alpha(int idx, uint16_t rgb) {
  unsigned a = hit_alpha[idx];
  return a ? a : (rgb ? 255u : 0u);
}
// Destination uses the native rotated top framebuffer layout.
static void blit_flip(uint16_t *dst, int height, int x, int y, int w, int h,
                      const Texture *t, int sx, int sy, int sw, int sh,
                      bool flip_v) {
  if (!dst || !t || !t->pixels || h <= 0 || h > 240 || w <= 0 || sw <= 0 ||
      sh <= 0 || sx < 0 || sy < 0 || x < 0 || y < 0 || x > 400 - w ||
      y > height - h || (unsigned)sx + (unsigned)sw > t->w ||
      (unsigned)sy + (unsigned)sh > t->h)
    return;
  unsigned row[240];
  for (int j = 0; j < h; j++)
    row[j] = flip_v ? (unsigned)(sy + sh - 1 - j * sh / h)
                    : (unsigned)(sy + j * sh / h);
  for (int i = 0; i < w; i++) {
    int u = sx + i * sw / w;
    for (int j = 0; j < h; j++) {
      uint32_t p = tex_get(t, u, row[j]);
      unsigned sa = p & 255;
      if (judge_alpha!=255) sa=div255(sa*judge_alpha);
      if (!sa)
        continue;
      int idx = (i + x) * height + height - 1 - y - j;
      uint16_t *d = dst + idx;
      unsigned sr = p >> 27, sg = (p >> 18) & 63, sb = (p >> 11) & 31;
      if (ui_alpha_mode && height == 240 && !ov_alpha_active) {
        unsigned da = ui_alpha[idx];
        if (!da || sa == 255u) {
          *d = (uint16_t)((sr << 11) | (sg << 5) | sb);
          ui_alpha[idx] = (uint8_t)sa;
          continue;
        }
        unsigned inv = 255u - sa;
        unsigned oa = sa + div255(da * inv);
        if (!oa)
          continue;
        unsigned dr = *d >> 11, dg = (*d >> 5) & 63, db = *d & 31;
        sr = blend_oa(sr * sa * 255u + dr * da * inv, oa, 31u);
        sg = blend_oa(sg * sa * 255u + dg * da * inv, oa, 63u);
        sb = blend_oa(sb * sa * 255u + db * da * inv, oa, 31u);
        *d = (uint16_t)((sr << 11) | (sg << 5) | sb);
        ui_alpha[idx] = (uint8_t)oa;
      } else if (ov_alpha_active && height == 240) {
        unsigned da = overlay_alpha(idx, *d);
        if (!da || sa == 255u) {
          uint16_t out565 = (uint16_t)((sr << 11) | (sg << 5) | sb);
          *d = out565 ? out565 : 0x0841u;
          hit_alpha[idx] = (uint8_t)sa;
          continue;
        }
        unsigned inv = 255u - sa;
        unsigned oa = sa + div255(da * inv);
        if (!oa)
          continue;
        unsigned dr = *d >> 11, dg = (*d >> 5) & 63, db = *d & 31;
        sr = blend_oa(sr * sa * 255u + dr * da * inv, oa, 31u);
        sg = blend_oa(sg * sa * 255u + dg * da * inv, oa, 63u);
        sb = blend_oa(sb * sa * 255u + db * da * inv, oa, 31u);
        uint16_t out565 = (uint16_t)((sr << 11) | (sg << 5) | sb);
        *d = out565 ? out565 : 0x0841u;
        hit_alpha[idx] = (uint8_t)oa;
      } else {
        if (sa < 255) {
          unsigned inv = 255u - sa;
          sr = div255(sr * sa + (*d >> 11) * inv);
          sg = div255(sg * sa + ((*d >> 5) & 63) * inv);
          sb = div255(sb * sa + (*d & 31) * inv);
        }
        *d = (uint16_t)((sr << 11) | (sg << 5) | sb);
      }
    }
  }
}
static void blit(uint16_t *dst, int height, int x, int y, int w, int h,
                 const Texture *t, int sx, int sy, int sw, int sh) {
  blit_flip(dst, height, x, y, w, h, t, sx, sy, sw, sh, false);
}
static inline void blend_ov_rgba(uint16_t *dst, int x, int y, unsigned r8,
                                 unsigned g8, unsigned b8, unsigned sa) {
  if (!sa || (unsigned)x >= 400u || (unsigned)y >= 240u)
    return;
  int idx = x * 240 + 239 - y;
  uint16_t *d = dst + idx;
  unsigned sr = r8 >> 3, sg = g8 >> 2, sb = b8 >> 3;
  if (transparent_play) {
    unsigned da = overlay_alpha(idx, *d);
    // Straight alpha: no division is needed for an empty or covered pixel.
    if (!da || sa == 255) {
      uint16_t rgb = (sr << 11) | (sg << 5) | sb;
      *d = rgb ? rgb : 0x0841u;
      hit_alpha[idx] = sa;
      return;
    }
    unsigned inv = 255u - sa;
    unsigned oa = sa + div255(da * inv);
    if (!oa)
      return;
    unsigned dr = *d >> 11, dg = (*d >> 5) & 63, db = *d & 31;
    sr = blend_oa(sr * sa * 255u + dr * da * inv, oa, 31u);
    sg = blend_oa(sg * sa * 255u + dg * da * inv, oa, 63u);
    sb = blend_oa(sb * sa * 255u + db * da * inv, oa, 31u);
    uint16_t out565 = (uint16_t)((sr << 11) | (sg << 5) | sb);
    *d = out565 ? out565 : 0x0841u;
    hit_alpha[idx] = (uint8_t)oa;
  } else {
    unsigned dr = *d >> 11, dg = (*d >> 5) & 63, db = *d & 31;
    unsigned inv = 255u - sa;
    sr = div255(sr * sa + dr * inv);
    sg = div255(sg * sa + dg * inv);
    sb = div255(sb * sa + db * inv);
    *d = (uint16_t)((sr << 11) | (sg << 5) | sb);
  }
}
static bool load(Texture *t, const char *n, unsigned w, unsigned h) {
  if (!tex_open(t, &data, n))
    return false;
  if (t->w == w && t->h == h)
    return true;
  tex_free(t);
  return false;
}
#include "labels.h"
enum {
  LOGO,
  BAR,
  NUMBER,
  SMALL,
  BIG,
  HOME_BAR,
  SONG_BAR,
  PANEL,
  INFO,
  HELP,
  HELP2,
  HUD,
  RES,
  WIN,
  CHAR_BAR,
  ROOM_BAR,
  SHOP_BAR,
  EDIT_BAR,
  LINK_BAR,
  REC_BAR,
  OPT_BAR,
  SHOP_PANEL,
  ROOM_PLAYER,
  EDIT_KEYS,
  EDIT_FRAME,
  MUSIC_BAR,
  ATLAS_COUNT
};
static const char *const atlases[ATLAS_COUNT] = {
    "title.png",           "menu_base_01.png",    "menu_base_02.png",
    "menu_base_03.png",    "menu_base_04.png",    "menu_title_home.png",
    "menu_title_rtmg.png", "home_base_01.png",    "home_base_02.png",
    "menu_help_01.png",    "menu_help_02.png",    "pv_num.png",
    "menu_result.png",     "result_win_nm.png",   "menu_title_crsl.png",
    "menu_title_room.png", "menu_title_shop.png", "menu_title_edit.png",
    "menu_title_adhk.png", "menu_title_plys.png", "menu_title_optn.png",
    "shop_base_01.png",    "room_base_01.png",    "edit_base_02.png",
    "edit_base_01.png", "menu_title_msbx.png"};
static Texture atl[ATLAS_COUNT];
static uint8_t font[4][384 * 384];
static uint16_t glyph[65536];
static unsigned next_char(const unsigned char **s) {
  unsigned c = *(*s)++;
  if (((c >= 0x81 && c <= 0x9f) || c >= 0xe0) && **s)
    c = c * 256 + *(*s)++;
  return c;
}
static bool front_load(void) {
  for (unsigned i = 0; i < ATLAS_COUNT; i++)
    if (!tex_open(&atl[i], &data, atlases[i]))
      return false;
  const CpkEntry *e = cpk_find(&data, "font.txt");
  static unsigned char table[8193];
  if (!e || e->size >= sizeof table ||
      !cpk_extract(&data, e, table, sizeof table, NULL, 0))
    return false;
  table[e->size] = 0;
  const unsigned char *s = table;
  unsigned row = 0, x = 0;
  while (*s) {
    unsigned c = next_char(&s);
    if (c == '\r')
      continue;
    if (c == '\n') {
      row++;
      x = 0;
      continue;
    }
    unsigned w = c > 255 ? 2 : 1;
    if (x + w > 64 || row >= 128)
      return false;
    if (c != 32 && !glyph[c])
      glyph[c] = 1 + row * 64 + x;
    x += w;
  }
  for (unsigned k = 0; k < 4; k++) {
    Texture t = {0};
    char name[32];
    snprintf(name, sizeof name, "font12dot_%02u.png", k + 1);
    if (!load(&t, name, 512, 512))
      return false;
    for (unsigned y = 0; y < 384; y++)
      for (unsigned u = 0; u < 384; u++)
        font[k][y * 384 + u] = tex_get(&t, u, y) & 255;
    tex_free(&t);
  }
  return true;
}
static uint16_t *screen;
static uint16_t borders[2][400 * 240];
// Only the two HUD strips carry coverage. Keep the rest of the scene clear.
static uint8_t border_alpha[2][400][80];
static int px(int v) { return (v * 400 + 240) / 480; }
static int py(int v) { return (v * 240 + 136) / 272; }
static void box(int x, int y, int w, int h, uint16_t color) {
  int x0 = px(x), x1 = px(x + w), y0 = py(y), y1 = py(y + h);
  if (x0 < 0)
    x0 = 0;
  if (y0 < 0)
    y0 = 0;
  if (x1 > 400)
    x1 = 400;
  if (y1 > 240)
    y1 = 240;
  for (int i = x0; i < x1; i++)
    for (int j = y0; j < y1; j++) {
      int idx = 240 * i + 239 - j;
      screen[idx] = color;
      if (ui_alpha_mode)
        ui_alpha[idx] = 255;
    }
}
static void tile_flip(const Texture *t, int u, int v, int w, int h, int x,
                      int y, bool flip_v) {
  if (!t || !t->pixels || u < 0 || v < 0 || w <= 0 || h <= 0 ||
      u + w > (int)t->w || v + h > (int)t->h || x < 0 || y < 0 || x + w > 480 ||
      y + h > 272)
    return;
  blit_flip(screen, 240, px(x), py(y), px(x + w) - px(x), py(y + h) - py(y), t,
            u, v, w, h, flip_v);
}
static void tile(const Texture *t, int u, int v, int w, int h, int x, int y) {
  tile_flip(t, u, v, w, h, x, y, false);
}
static void part_flip(int id, int u, int v, int w, int h, int x, int y,
                      bool flip_v) {
  if (id < 0 || id >= ATLAS_COUNT)
    return;
  tile_flip(atl + id, u, v, w, h, x, y, flip_v);
}
static void part(int id, int u, int v, int w, int h, int x, int y) {
  part_flip(id, u, v, w, h, x, y, false);
}
static int label_px_width(const char *str) {
  if (!str)
    return 0;
  const unsigned char *s = (const unsigned char *)str;
  int w = 0;
  while (*s) {
    unsigned c = next_char(&s);
    w += c > 255 ? 12 : 6;
  }
  return w;
}
static void label_screen(int sx, int sy, const char *str, int clip_x0,
                         int clip_x1, uint16_t color) {
  if (!str || sy < 0 || sy + 12 > 240)
    return;
  if (clip_x0 < 0)
    clip_x0 = 0;
  if (clip_x1 > 400)
    clip_x1 = 400;
  const unsigned char *s = (const unsigned char *)str;
  int x = sx;
  while (*s) {
    unsigned c = next_char(&s);
    int pos = glyph[c] - 1, w = c > 255 ? 12 : 6;
    if (x >= clip_x1)
      break;
    if (pos >= 0 && x + w > clip_x0) {
      unsigned u = (pos % 64) * 6, v = (pos / 64 % 32) * 12, k = pos / 2048;
      for (int i = 0; i < w; i++) {
        int dx = x + i;
        if (dx < clip_x0 || dx >= clip_x1)
          continue;
        for (int j = 0; j < 12; j++) {
          unsigned a = font[k][(v + j) * 384 + u + i];
          if (a >= 64) {
            int idx = dx * 240 + 239 - sy - j;
            if (ov_alpha_active) {
              blend_ov_rgba(screen,dx,sy+j,(color>>11)*255/31,
                            ((color>>5)&63)*255/63,(color&31)*255/31,a);
              continue;
            }
            if (a > 190 || ui_alpha_mode) {
              if (ui_alpha_mode && a <= 190 && ui_alpha[idx]) {
                // Glyph antialiasing must not erase the panel under it.
                unsigned da = ui_alpha[idx], inv = 255 - a;
                unsigned oa = a + div255(da * inv);
                uint16_t d = screen[idx];
                unsigned r = blend_oa((color>>11)*a*255u + (d>>11)*da*inv,oa,31);
                unsigned g = blend_oa(((color>>5)&63)*a*255u + ((d>>5)&63)*da*inv,oa,63);
                unsigned b = blend_oa((color&31)*a*255u + (d&31)*da*inv,oa,31);
                screen[idx] = (r<<11)|(g<<5)|b;
                ui_alpha[idx] = oa;
              } else {
                screen[idx] = color;
                if (ui_alpha_mode) ui_alpha[idx] = a > 190 ? 255 : a;
              }
            } else {
              uint16_t d = screen[idx];
              unsigned sr = color >> 11, sg = (color >> 5) & 63, sb = color & 31;
              unsigned dr = d >> 11, dg = (d >> 5) & 63, db = d & 31;
              unsigned inv = 255u - a;
              screen[idx] = (uint16_t)((((sr * a + dr * inv) / 255u) << 11) |
                                       (((sg * a + dg * inv) / 255u) << 5) |
                                       ((sb * a + db * inv) / 255u));
            }
          }
        }
      }
    }
    x += w;
  }
}
static void label_center(int cx, int top, const char *str, uint16_t color) {
  int w = label_px_width(str);
  label_screen(px(cx) - w / 2, py(top), str, 0, 400, color);
}
static void label(int left, int top, const char *str, int limit,
                  uint16_t color) {
  if (!str || left < 0 || top < 0 || limit > 480)
    return;
  label_screen(px(left), py(top), str, 0, px(limit), color);
}
static void draw_circle_badge(int cx, int cy, int r, uint16_t fill,
                              uint16_t ring, const char *ch) {
  int sx = px(cx), sy = py(cy);
  for (int dx = -r; dx <= r; dx++)
    for (int dy = -r; dy <= r; dy++) {
      int d2 = dx * dx + dy * dy;
      if (d2 > r * r)
        continue;
      int x = sx + dx, y = sy + dy;
      if ((unsigned)x >= 400u || (unsigned)y >= 240u)
        continue;
      int idx = x * 240 + 239 - y;
      screen[idx] = d2 >= (r - 1) * (r - 1) ? ring : fill;
      if (ui_alpha_mode)
        ui_alpha[idx] = 255;
    }
  label_screen(sx - 2, sy - 6, ch, 0, 400, 65535);
}
static void draw_marquee(const char *str, unsigned anim_ms) {
  int w = label_px_width(str);
  if (w <= 0)
    return;
  int span = 392 + w + 48;
  int off = (int)((anim_ms * 36u / 1000u) % (unsigned)span);
  int x = 396 - off;
  label_screen(x, py(255), str, 4, 396, 65535);
}
static void control_strip(const char *const *keys,const char *const *actions,
                          int n,unsigned ms) {
  int widths[8],span=0;
  for(int i=0;i<n;i++){
    widths[i]=label_px_width(keys[i])+10;
    span+=widths[i]+label_px_width(actions[i])+14;
  }
  int first=8-(int)((ms*34u/1000u)%(unsigned)span);
  for(int x=first;x<396;) {
    for(int i=0;i<n;i++){
      int w=widths[i];
      if(x+w>4 && x<396) {
        for(int dx=0;dx<w;dx++) for(int dy=0;dy<13;dy++){
          if(x+dx<4 || x+dx>=396) continue;
          if((dx<2 || dx>=w-2) && (dy==0 || dy==12)) continue;
          int idx=(x+dx)*240+239-py(255)-dy;
          screen[idx]=0xdedf;
          if(ui_alpha_mode) ui_alpha[idx]=255;
        }
        label_screen(x+5,py(255),keys[i],4,396,0x0844);
      }
      x+=w+3;
      label_screen(x,py(255),actions[i],4,396,65535);
      x+=label_px_width(actions[i])+11;
    }
    if(span<=388) break;
  }
}
static void draw_stars_10(int x, int y, unsigned stars) {
  if (stars > 10u)
    stars = 10u;
  for (unsigned i = 0; i < 10u; i++) {
    int sx = x + (int)i * 12;
    if (i < stars)
      blit(screen, 240, px(sx), py(y), 10, 10, atl + RES, 144, 210, 18, 18);
    else
      box(sx + 4, y + 4, 2, 2, 0x4228);
  }
}
static void box_alpha(int x, int y, int w, int h, uint16_t color, uint8_t a) {
  int x0 = px(x), y0 = py(y), x1 = px(x + w), y1 = py(y + h);
  if (x0 < 0)
    x0 = 0;
  if (y0 < 0)
    y0 = 0;
  if (x1 > 400)
    x1 = 400;
  if (y1 > 240)
    y1 = 240;
  unsigned sr = color >> 11, sg = (color >> 5) & 63, sb = color & 31;
  unsigned inv = 255u - a;
  for (int i = x0; i < x1; i++)
    for (int j = y0; j < y1; j++) {
      int idx = 240 * i + 239 - j;
      if (ui_alpha_mode) {
        unsigned da = ui_alpha[idx];
        if (!da || a == 255u) {
          screen[idx] = color;
          ui_alpha[idx] = a;
          continue;
        }
        unsigned oa = a + div255(da * inv);
        if (!oa)
          continue;
        uint16_t d = screen[idx];
        unsigned dr = d >> 11, dg = (d >> 5) & 63, db = d & 31;
        screen[idx] =
            (uint16_t)((blend_oa(sr * a * 255u + dr * da * inv, oa, 31u) << 11) |
                       (blend_oa(sg * a * 255u + dg * da * inv, oa, 63u) << 5) |
                       blend_oa(sb * a * 255u + db * da * inv, oa, 31u));
        ui_alpha[idx] = (uint8_t)oa;
      } else {
        uint16_t d = screen[idx];
        unsigned dr = d >> 11, dg = (d >> 5) & 63, db = d & 31;
        screen[idx] = (uint16_t)((div255(sr * a + dr * inv) << 11) |
                                 (div255(sg * a + dg * inv) << 5) |
                                 div255(sb * a + db * inv));
      }
    }
}
static void draw_lock_icon(int x, int y) {
  part(NUMBER, 32, 106, 14, 14, x, y);
}
static void draw_new_badge(int x, int y) {
  part(NUMBER, 0, 82, 20, 8, x, y);
}
static void draw_set_badge(int x, int y) {
  part(NUMBER, 0, 90, 20, 8, x, y);
}
static void draw_scroll_arrows(bool can_up, bool can_dn) {
  part_flip(BAR, can_up ? 196 : 212, 70, 16, 16, 14, 49, false);
  part_flip(BAR, can_dn ? 196 : 212, 70, 16, 16, 13, 222, true);
}
static void draw_scrollbar(int x, int y0, int h, int pos, int vis, int total) {
  if (total <= vis || h < 24)
    return;
  part(BAR, 186, 70, 10, 10, x, y0);
  for (int y = y0 + 10; y < y0 + h - 10; y += 8)
    part(BAR, 186, 80, 10, y + 8 <= y0 + h - 10 ? 8 : (y0 + h - 10 - y), x, y);
  part(BAR, 186, 88, 10, 10, x, y0 + h - 10);
  int track = h - 20;
  int thumb = (track * vis) / total;
  if (thumb < 12)
    thumb = 12;
  int range = total - vis;
  int ty = y0 + 10 + (range > 0 ? ((track - thumb) * pos) / range : 0);
  box(x + 3, ty, 4, thumb, 0x361f);
}
static void draw_header_dp(int header, unsigned dp) {
  if (header == -8) {
    Texture *t = get_lazy_atlas(8);
    if (t) {
      blit(screen, 240, 0, 0, 400, py(24), t, 32, 0, 480, 24);
      blit(screen, 240, 0, 0, px(208), py(24), t, 32, 24, 208, 24);
    } else {
      part(CHAR_BAR, 32, 0, 480, 24, 0, 0);
      part(CHAR_BAR, 32, 24, 208, 24, 0, 0);
    }
  } else {
    part(header, 32, 0, 480, 24, 0, 0);
    part(header, 32, 24, 208, 24, 0, 0);
  }
  /* Replace nearest-neighbor shredded baked "POINT" with crisp text + uniform 8px digits */
  box(371, 5, 39, 10, 0x0863);
  label_screen(px(372), py(4), "POINT", 0, 400, 0xc7ff);
  if (dp > 9999999u)
    dp = 9999999u;
  int dx0 = 398 - 7 * 8;
  for (int d = 6; d >= 0; d--) {
    unsigned dig = dp % 10u;
    blit(screen, 240, dx0 + d * 8, py(2), 8, 13, atl + NUMBER, (int)dig * 10,
         20, 10, 16);
    dp /= 10u;
  }
}
static void popup_sized_alpha(int x, int y, int cols, int rows, uint8_t fill_a) {
  int w = 120 + cols * 16, h = 92 + rows * 16;
  box_alpha(x + 6, y + 6, w - 12, h - 12, 0x0021, fill_a);
  for (int j = 0; j < 3; j++) {
    int v = j == 0 ? 124 : j == 1 ? 170 : 186;
    int th = j == 1 ? 16 : 46;
    int rr_max = j == 1 ? rows : 1;
    for (int rr = 0; rr < rr_max; rr++) {
      int dy = y + (j == 0 ? 0 : j == 1 ? 46 + rr * 16 : 46 + rows * 16);
      part(BAR, 0, v, 60, th, x, dy);
      for (int c = 0; c < cols; c++)
        part(BAR, 60, v, 16, th, x + 60 + c * 16, dy);
      part(BAR, 76, v, 60, th, x + 60 + cols * 16, dy);
    }
  }
}
static void popup_sized(int x, int y, int cols, int rows) {
  popup_sized_alpha(x, y, cols, rows, 255);
}
static void popup(int x, int y) { popup_sized(x, y, 6, 1); }
void art_notice(uint16_t *dst) {
  screen = dst;
  popup_sized(48, 77, 16, 2);
  for (int i = 0; i < 4; i++)
    label(60, 100 + 20 * i, words[17 + i], 421, 65535);
  part(HELP, 32, 110, 480, 18, 0, 254);
  label(426, 255, "A", 440, 0x5fdf);
  label(443, 255, words[21], 479, 65535);
}
void art_demo(uint16_t *dst, unsigned time) {
  screen = dst;
  if ((time / 450000) % 2 == 0)
    part(LOGO, 0, 32, 208, 16, 6, 235);
  part(LOGO, 0, 48, 208, 16, 6, 251);
}
/* Room windows share the stretchable border, title and cursor in menu_base_01. */
static void room_strip(int u,int v,int w,int h,int x,int y,int dw,int dh) {
  blit(screen,240,px(x),py(y),px(x+dw)-px(x),py(y+dh)-py(y),atl+BAR,u,v,w,h);
}
static void room_window(int w,int y,int n,int top,int count,const char *title_text) {
  int h=n*20+28-(n==6?10:0);
  room_strip(0,0,186,32,7,y,w,32);
  /* Stretch the body separately from the fixed scrollbar gutter. */
  for (int i=0;i<3;i++) {
    int v=i==0?32:i==1?50:96, sh=i==0?18:i==1?46:8;
    int dy=y+(i==0?28:i==1?46:h+22), dh=i==1?h-24:sh;
    room_strip(0,v,166,sh,7,dy,w-20,dh);
    room_strip(166,v,20,sh,w-13,dy,20,dh);
  }
  label_center(7+w/2,y+7,title_text,65535);
  label(18,y+7,"<",40,0x867a);
  label(w-12,y+7,">",w+4,0x867a);
  int length=h-32, thumb=count>n ? length*n/count : length;
  int offset=count>n ? (length-thumb)*top/(count-n) : 0;
  box(w-5,y+46+offset,4,thumb,0x361f);
  part(BAR,top?196:212,70,16,16,w-11,y+29);
  part_flip(BAR,top+n<count?196:212,70,16,16,w-11,y+h+13,true);
}
static void room_row(int w,int y,int row,bool selected_row,const char *name) {
  int top=y+44+row*20;
  room_strip(selected_row?136:4,selected_row?124:106,selected_row?120:160,
             selected_row?18:16,11,top,w-26,17);
  label(31,top+2,name,w-18,selected_row?65535:0xbdf7);
}
static void menu_controls(const Game *g,int mode,unsigned anim_ms) {
  const char *const *L_words = g->save.lang ? words_en : words;
  if (mode==MENU || mode==MENU_DIFF) {
    const char *keys[]={"D-PAD","L","R","Y","X","A","B","START"};
    const char *actions[]={L_words[5],L_words[35],L_words[36],L_words[37],
                            L_words[38],L_words[26],L_words[7],L_words[34]};
    control_strip(keys,actions,8,anim_ms);
  } else {
    const char *keys[]={"D-PAD","A","SELECT","C-PAD"};
    const char *actions[]={L_words[5],L_words[26],L_words[32],L_words[33]};
    control_strip(keys,actions,4,anim_ms);
  }
}
/* The help strip is exactly the bottom two tile rows on the 400x240 HUD. */
void art_refresh_controls(uint16_t *dst,const Game *g,int mode,unsigned ms) {
  screen=dst;
  ui_alpha_mode=true;
  for (unsigned x=0;x<400;x++) {
    memset(dst+240*x,0,16*sizeof *dst);
    memset(ui_alpha+240*x,0,16);
  }
  part(HELP,32,110,480,18,0,254);
  menu_controls(g,mode,ms);
}
void art_front(uint16_t *dst, const Game *g, int mode, unsigned anim_ms) {
  screen = dst;
  char tmp[64];
  const int white = 65535, muted = 0x9cd3, blue = 0x5fdf;
  if (mode == HOME && g->intro_ms) return;
  if (mode == TITLE) {
    int bob = 0;
    part(LOGO, 0, 64, 262, 122, 212, 42 + bob);
    if (g->title_menu) {
      // PSP lettering and selection outlines are already in both title atlases.
      part(LOGO, 0, g->title_sel == 0 ? 0 : 16, 136, 16, 0, 213);
      part(LOGO, 136, g->title_sel == 1 ? 0 : 16, 136, 16, 0, 232);
      part(LOGO, 262, g->title_sel == 2 ? 64 : 80, 218, 16, 0, 251);
      part(LOGO, 208, 32, 208, 32, 272, 238);
    } else {
      bool blink = ((anim_ms / 450u) & 1u) != 0;
      if (!blink)
        part(LOGO, 0, 32, 208, 16, 272, 238);
      part(LOGO, 0, 48, 208, 16, 272, 254);
    }
    return;
  }
  const char *const *L_songs = g->save.lang ? songs_en : songs;
  const char *const *L_home = g->save.lang ? home_en : home;
  const char *const *L_words = g->save.lang ? words_en : words;
  const char *const *L_m29 = g->save.lang ? m29_en : m29_jp;
  const char *const *L_scats = g->save.lang ? shop_cats_en : shop_cats_jp;
  const char *const *L_stabs = g->save.lang ? shop_tabs_en : shop_tabs_jp;
  const char *const *L_rmenu = g->save.lang ? room_menu_en : room_menu_jp;
  const char *const *L_rec = g->save.lang ? rec_menu_en : rec_menu_jp;
  const char *const *L_opt = g->save.lang ? opt_en : opt_jp;
  const char *const *L_edit = g->save.lang ? edit_en : edit_jp;
  const char *const *L_adhoc = g->save.lang ? adhoc_en : adhoc_jp;
  const char *const *L_chars = g->save.lang ? shop_char_en : shop_char_jp;
  const char *const *L_rooms = g->save.lang ? shop_room_en : shop_room_jp;
  int sel = g->sel >= 0 && g->sel < 64 ? g->sel : 0;
  int diff = g->diff & 3;
  if (mode == PV_START) {
    if (!pv_start_tex.pixels)
      return;
    const SaveSlot *slot = &g->save.slots[sel][diff];
    tile(&pv_start_tex, 0, 0, 480, 272, 0, 0);
    tile(&pv_start_tex, 0, 272, 480, 88, 0, 12);
    static const int du[] = {0, 96, 192, 288}, dw[] = {96, 96, 96, 104};
    tile(&pv_start_tex, du[diff], 464, dw[diff], 24, 68, 124);
    /* Help / Challenge item badge if equipped */
    if (!g->watch_mode && g->pv[sel] != 97 && g->help_equipped >= 1 &&
        g->help_equipped <= 5) {
      if (g->help_equipped <= 3)
        tile(&pv_start_tex, 392, 464, 40, 24, 168, 124);
      else
        tile(&pv_start_tex, 435, 464, 50, 24, 168, 124);
    }
    int stars = (int)song_stars(sel, diff);
    if (stars > 10)
      stars = 10;
    int shown_stars = (int)(anim_ms / 100u);
    if (shown_stars > stars)
      shown_stars = stars;
    for (int i = 0; i < 10; i++) {
      int sx = 220 + i * 20;
      tile(&pv_start_tex, 480, i < shown_stars ? 24 : 0, 24, 24, sx, 124);
      if (i < shown_stars && ((anim_ms / 250u + (unsigned)i) % 3u) == 0u)
        tile(&pv_start_tex, 480, 48, 24, 24, sx, 124);
    }
    tile(&pv_start_tex, 0, 360, 96, 80, 68, 146);
    static const int val_y[3] = {154, 181, 211};
    unsigned vals[3] = {(unsigned)slot->score, (unsigned)slot->best_combo,
                        (unsigned)slot->plays};
    for (int r = 0; r < 3; r++) {
      unsigned v = vals[r];
      int digits_n = (r == 0) ? 7 : 4;
      char nb[12];
      snprintf(nb, sizeof nb, "%u", v);
      int len = (int)strlen(nb);
      if (len > digits_n)
        len = digits_n;
      for (int i = 0; i < len; i++) {
        int d = nb[i] - '0';
        if (d < 0 || d > 9)
          d = 0;
        tile(&pv_start_tex, 96 + d * 16, 360, 16, 16, 398 - (len - 1 - i) * 14,
             val_y[r]);
      }
    }
    if (g->hit_se <= 0) {
      tile(&pv_start_tex, 96, 440, 120, 16, 0, 249);
    } else {
      tile(&pv_start_tex, 96, 424, 120, 16, 0, 249);
      int d = g->hit_se <= 9 ? g->hit_se : 1;
      tile(&pv_start_tex, 96 + d * 16, 360, 16, 16, 77, 249);
    }
    if (g->pv[sel] != 97 && !g->watch_mode) {
      label(198, 251, "Y", 216, blue);
      tile(&pv_start_tex, 232, 408, 72, 16, 222, 249);
    }
    label(302, 251, "A", 320, blue);
    tile(&pv_start_tex, 96, 408, 64, 16, 322, 249);
    label(386, 251, "B", 404, blue);
    tile(&pv_start_tex, 160, 408, 72, 16, 406, 249);
    if (g->pv_rank_overlay) {
      unsigned tot = g->chart.count;
      box_alpha(0, 0, 480, 272, 0x0000, 150);
      popup_sized_alpha(96, 54, 10, 4, 235);
      label_center(240, 74, L_m29[66], blue);
      snprintf(tmp, sizeof tmp, "%s  %u", L_m29[67], tot);
      label_center(240, 96, tmp, white);
      snprintf(tmp, sizeof tmp, "EXCELLENT (97%%)  %u",
               (tot * 97u + 99u) / 100u);
      label(126, 120, tmp, 368, 0xffe0);
      snprintf(tmp, sizeof tmp, "GREAT     (95%%)  %u",
               (tot * 95u + 99u) / 100u);
      label(126, 140, tmp, 368, 0x5fdf);
      snprintf(tmp, sizeof tmp, "STANDARD  (85%%)  %u",
               (tot * 85u + 99u) / 100u);
      label(126, 160, tmp, 368, white);
      draw_circle_badge(216, 189, 6, 0x02bf, 0x5fdf, "B");
      label(226, 182, L_words[7], 310, white);
    }
    return;
  }
  if (mode == DATA_INFO) {
    draw_header_dp(OPT_BAR, (unsigned)g->save.total_dp);
    part(HELP, 32, 110, 480, 18, 0, 254);
    popup_sized_alpha(28, 42, 19, 6, 235);
    label_center(240, 62, L_m29[56], white);
    label_center(240, 80, L_m29[57], white);
    label_center(240, 98, L_m29[58], white);
    label_center(240, 116, L_m29[59], white);
    label_center(240, 142, L_m29[64], blue);
    snprintf(tmp, sizeof tmp, "%d SONGS / %d MODULES", g->songs,
             g->module_count);
    label_center(240, 164, tmp, muted);
    label(260, 255, "A", 281, blue);
    label(279, 255, L_words[21], 347, white);
    label(357, 255, "B", 375, blue);
    label(376, 255, L_words[27], 459, white);
    goto draw_popup;
  }
  if (mode == ONBOARD) {
    if (g->picker || g->lesson) {
      part(OPT_BAR, 32, 0, 480, 24, 0, 0);
      box(21,2,173,19,0x0864);
      label(24, 4, g->picker ? "SYSTEM DATA" : "TUTORIAL", 380, white);
      popup_sized_alpha(16,38,20,7,232);
      if (g->picker) {
        label_center(240,55,g->picker==1?"NEW GAME - SELECT SLOT":"LOAD SYSTEM DATA",white);
        for (int i=0;i<3;i++) {
          char row[80];
          unsigned t=g->slot_sec[i];
          if (g->valid_slot[i])
            snprintf(row,sizeof row,"%c %02d   %u DP    %02uH %02uM",i==g->cursor?'>':' ',i+1,g->slot_dp[i],t/3600,t/60%60);
          else snprintf(row,sizeof row,"%c %02d   %s",i==g->cursor?'>':' ',i+1,g->occupied[i]?"DAMAGED":"EMPTY");
          label(68,89+28*i,row,440,i==g->cursor?blue:white);
        }
        if (g->slot_confirm) {
          snprintf(tmp,sizeof tmp,"%s SLOT %02d?  A: CONFIRM   B: CANCEL",
                   g->picker==1?"OVERWRITE":"DELETE",g->cursor+1);
          label_center(240,190,tmp,0xffe0);
        } else {
          const char *msg=g->onboard_msg==4?"SLOT UNAVAILABLE":
            g->onboard_msg==5?"SD CARD ERROR":g->onboard_msg==2?"SAVE DELETED":
            g->picker==2 && g->occupied[g->cursor] ? "UP/DOWN   A: LOAD   X: DELETE   B: BACK":
            "UP/DOWN   A: OK   B: BACK";
          label_center(240,190,msg,white);
        }
      } else {
        static const char *const lesson[]={"","PRESS X OR TAP THE TOP","PRESS A OR TAP RIGHT","PRESS B OR TAP THE BOTTOM","PRESS Y OR TAP LEFT","D-PAD UP ALSO PLAYS X","D-PAD RIGHT ALSO PLAYS A","D-PAD DOWN ALSO PLAYS B","D-PAD LEFT ALSO PLAYS Y","PRESS A AND RIGHT TOGETHER","HOLD B UNTIL THE END NOTE","A: PLAY THE TUTORIAL   B: BACK"};
        label_center(240,54,"IEVAN POLKKA - TRAINING",blue);
        label_center(240,86,g->lesson<9?"HIT WHEN THE SYMBOLS OVERLAP":g->lesson==9?"DOUBLE NOTES":g->lesson==10?"HOLD NOTES":"READY FOR MUSIC",white);
        label_center(240,126,g->practice_hold?(g->practice_ms>=600?"RELEASE B NOW":"KEEP HOLDING"):lesson[g->lesson],blue);
        label_center(240,178,"START: EXIT TRAINING",white);
      }
      return;
    }
    int st = g->onboard_step;
    if (st < 0)
      st = 0;
    if (st > 10)
      st = 10;
    int sec = st <= 5 ? 0 : st <= 7 ? 1 : 2;
    const char *const *titles = g->save.lang ? onboard_title_en : onboard_title;
    const char *const *lines =
        g->save.lang ? onboard_pages_en[st] : onboard_pages[st];
    part(OPT_BAR, 32, 0, 480, 24, 0, 0);
    label(24, 5, titles[sec], 380, white);
    // Wrap by actual glyph advances (6/12 pixels) and count English lines
    // independently. Empty source lines count as paragraph breaks.
    char rows[14][192] = {{0}};
    int count = 0;
    for (int i = 0; i < 10 && lines[i]; ++i) {
      const unsigned char *cur = (const unsigned char *)lines[i];
      if (!*cur) {
        if (count && count < 14 && rows[count-1][0]) ++count;
        continue;
      }
      while (*cur && count < 14) {
        const unsigned char *begin = cur, *space = NULL;
        int width = 0;
        while (*cur) {
          const unsigned char *next = cur;
          unsigned code = next_char(&next);
          width += code > 255 ? 12 : 6;
          if (width > 330 || next-begin >= 192) break;
          if (code == ' ') space = cur;
          cur = next;
        }
        if (*cur && space && space > begin) cur = space;
        memcpy(rows[count++], begin, (size_t)(cur-begin));
        while (*cur == ' ') ++cur;
      }
    }
    while (count && !rows[count-1][0]) --count;
    int line_h = count > 10 ? 15 : 17;
    int body = count * line_h;
    int tiles = (body + 36 - 92 + 15) / 16;
    if (tiles < 0) tiles = 0;
    int height = 92 + 16 * tiles, top = 138 - height/2;
    popup_sized_alpha(20, top, 20, tiles, 232);
    for (int i=0; i<count; i++)
      label(42, top + (height-body)/2 + i*line_h, rows[i], 438, white);
    if (st == 9 && g->onboard_msg == 2)
      label_center(240, 206, "SAVE DELETED", blue);
    else if (st == 9 && g->onboard_msg == 3)
      label_center(240, 206, L_words[25], 0xf9e6);
    if (st <= 2 || st == 4 || st == 7) {
      part(HELP, 32, 110, 480, 18, 0, 254);
      label(392, 255, "A", 408, blue);
      label(410, 255, L_words[28], 478, white);
    } else if (st == 3) {
      part(HELP, 32, 110, 480, 18, 0, 254);
      label(270, 255, "A", 286, blue);
      label(288, 255, L_words[29], 360, white);
      label(368, 255, "B", 384, blue);
      label(386, 255, L_words[27], 478, white);
    } else if (st == 9) {
      part(HELP, 32, 110, 480, 18, 0, 254);

      label(306, 255, "A", 322, blue);
      label(324, 255, L_words[30], 392, white);
      label(400, 255, "B", 416, blue);
      label(418, 255, L_words[7], 478, white);
    }
    return;
  }
  bool song = mode == MENU || mode == MENU_DIFF || mode == CONFIRM;
  int header = (song || mode == RHYTHM || mode == EXTRA || mode == HELP_SELECT)
                   ? SONG_BAR
                   : HOME_BAR;
  switch (mode) {
  case MODULE:
    header = CHAR_BAR;
    break;
  case MODULE_LIST:
    header = -8; /* lazy menu_title_modl.png */
    break;
  case ROOM:
  case ROOM_INSIDE:
    header = ROOM_BAR;
    break;
  case SHOP:
    header = SHOP_BAR;
    break;
  case EDIT:
  case EDIT_SELECT:
  case NOTES:
    header = EDIT_BAR;
    break;
  case LINK_MENU:
    header = LINK_BAR;
    break;
  case RECORDS:
  case RECORDS_SUB:
  case DETAILS:
    header = REC_BAR;
    break;
  case OPTIONS:
    header = OPT_BAR;
    break;
  }
  if (mode != ROOM_INSIDE || g->room_sub>=TIMER_SETUP)
    draw_header_dp(header, (unsigned)g->save.total_dp);
  else if (!g->room_view_only && g->room_sub >= MUSIC_MENU) {
    part(MUSIC_BAR,32,0,480,24,0,0);
    part(MUSIC_BAR,32,24,208,24,0,0);
  }
  if (mode==ROOM_INSIDE && !ui_alpha_mode && (g->room_sub<MUSIC_MENU || g->room_view_only)) box(0,0,480,22,0x0843);
  if (mode==ROOM_INSIDE) part(ROOM_PLAYER,126,88,20,20,451,23);
  part(HELP, 32, 110, 480, 18, 0, 254);

  if (mode == CONFIRM) {
    static const char *const ulevels[4] = {"EASY", "NORMAL", "HARD", "EXTREME"};
    box_alpha(0, 0, 480, 24, 0x0000, 175);
    box_alpha(0, 254, 480, 18, 0x0000, 175);
    const char *sname = sel < 37 ? L_songs[sel] : "PV";
    int tw = label_px_width(sname);
    int cols = 2;
    while (cols < 12 && (120 + cols * 16 - 24) * 5 / 6 < tw)
      cols++;
    int pw = 120 + cols * 16;
    int px0 = (480 - pw) / 2;
    popup_sized_alpha(px0, 76, cols, 2, 220);
    if (g->watch_mode) {
      label_center(240, 108, sname, white);
      label_center(240, 130, L_m29[13], white);
    } else {
      label_center(240, 100, sname, white);
      label_center(240, 120, ulevels[diff], white);
      label_center(240, 140, L_words[13], white);
    }
    draw_circle_badge(194, 169, 6, 0x1a5f, 0x5fdf, "A");
    label(204, 162, L_words[14], 246, white);
    draw_circle_badge(256, 169, 6, 0x02bf, 0x5fdf, "B");
    label(266, 162, L_words[15], 320, white);
    return;
  }

  /* ==================== SHOP ==================== */
  if (mode == SHOP) {
    /* Right backdrop (233,23,258x236) and panel (274,17,186x218) */
    part(SHOP_PANEL, 186, 0, 258, 236, 222, 23);
    part(SHOP_PANEL, 0, 0, 186, 218, 274, 17);
    if (g->shop_stage == 0) {
      /* Category select window (4 categories) */
      box_alpha(12, 54, 210, 162, 0x0021, 225);
      box(12, 54, 210, 2, 0x361f);
      box(12, 214, 210, 2, 0x361f);
      box(12, 54, 2, 162, 0x361f);
      box(220, 54, 2, 162, 0x361f);
      label_center(117, 62, L_m29[0], blue);
      box(22, 80, 190, 1, 0x5fdf);
      for (int i = 0; i < SHOP_CATS; i++) {
        int ry = 92 + i * 28;
        if (i == g->shop_cat) {
          part(BAR, 136, 142, 52, 18, 20, ry - 3);
          for (int k = 0; k < 5; k++)
            part(BAR, 188, 142, 16, 18, 72 + k * 16, ry - 3);
          part(BAR, 204, 142, 52, 18, 152, ry - 3);
        }
        label(32, ry, L_scats[i], 204, i == g->shop_cat ? white : muted);
      }
      label_center(367, 118, L_home[3], white);
      label_center(367, 142, L_scats[g->shop_cat & 3], blue);
      snprintf(tmp, sizeof tmp, "DP: %u", (unsigned)g->save.total_dp);
      label_center(367, 192, tmp, white);
      label(19, 255, "UP/DN", 70, blue);
      label(72, 255, L_words[5], 150, white);
      label(260, 255, "A", 281, blue);
      label(279, 255, L_words[6], 347, white);
      label(357, 255, "B", 375, blue);
      label(376, 255, L_words[7], 459, white);
    } else {
      int cat = g->shop_cat & 3;
      int sc = (int)shop_cat_sc_start[cat] +
               (g->shop_tab % (int)shop_cat_sc_cnt[cat]);
      int n = shop_sc_count(sc);
      int cur = g->shop_sel;
      if (cur >= n)
        cur = n > 0 ? n - 1 : 0;
      if (cur < 0)
        cur = 0;
      /* Left item list window */
      box_alpha(8, 34, 248, 208, 0x0021, 225);
      box(8, 34, 248, 2, 0x361f);
      box(8, 240, 248, 2, 0x361f);
      box(8, 34, 2, 208, 0x361f);
      box(254, 34, 2, 208, 0x361f);
      if (shop_cat_sc_cnt[cat] > 1) {
        label(16, 42, "<", 28, blue);
        label_center(130, 42, L_stabs[sc], white);
        label(232, 42, ">", 244, blue);
      } else {
        label_center(130, 42, L_stabs[sc], white);
      }
      box(16, 59, 232, 1, 0x5fdf);
      int vis = 7;
      int win = n <= vis ? 0 : cur - 3;
      if (win < 0)
        win = 0;
      if (win > n - vis)
        win = n - vis;
      for (int r = 0; r < vis && win + r < n; r++) {
        int row = win + r;
        int id = shop_sc_item_id(sc, row);
        int ry = 68 + r * 24;
        bool act = (row == cur);
        bool unl = save_shop_item_unlocked(&g->save, sc, id);
        int stock = save_shop_item_stock(&g->save, sc, id);
        int max_s = save_shop_item_max(sc);
        if (act) {
          part(BAR, 136, 142, 52, 18, 14, ry - 3);
          for (int k = 0; k < 7; k++)
            part(BAR, 188, 142, 16, 18, 66 + k * 16, ry - 3);
          part(BAR, 204, 142, 52, 18, 178, ry - 3);
        }
        if (unl) {
          const char *iname =
              (sc == 3 && g->save.lang) ? shop_help_en[id] : shop_item_name(sc, id);
          int price = shop_item_price(sc, id);
          label(20, ry, iname, 188,
                stock >= max_s ? muted : (act ? white : 0xce59));
          snprintf(tmp, sizeof tmp, "%d", price);
          int pw = label_px_width(tmp);
          label_screen(px(236) - pw, py(ry), tmp, 0, px(240),
                       stock >= max_s ? muted : blue);
        } else {
          draw_lock_icon(20, ry - 1);
          label(38, ry, L_m29[68], 188, muted);
        }
      }
      draw_scrollbar(242, 64, 170, win, vis, n);
      /* Right preview panel */
      if (n > 0) {
        int id = shop_sc_item_id(sc, cur);
        bool unl = save_shop_item_unlocked(&g->save, sc, id);
        int stock = save_shop_item_stock(&g->save, sc, id);
        int max_s = save_shop_item_max(sc);
        uint8_t pa = 2, pf = 7;
        if (unl)
          shop_item_preview(sc, id, &pa, &pf);
        Texture *ta = get_lazy_atlas(pa <= 7 ? (int)pa : 2);
        if (ta) {
          unsigned cols = ta->w / 64u;
          if (cols) {
            unsigned sx = (pf % cols) * 64u, sy = (pf / cols) * 64u;
            if (sx + 64u <= ta->w && sy + 64u <= ta->h)
              blit(screen, 240, px(335), py(47), px(64), py(64), ta, (int)sx,
                   (int)sy, 64, 64);
          }
        }
        if (g->shop_sub == 1) {
          box_alpha(282, 126, 170, 92, 0x0000, 180);
          label_center(367, 162, L_m29[2], 0xf9e6);
        } else if (g->shop_sub == 3) {
          box_alpha(282, 126, 170, 92, 0x0000, 180);
          label_center(367, 162, L_m29[3], 0xf9e6);
        } else if (g->shop_sub == 2) {
          box_alpha(280, 122, 174, 98, 0x0021, 210);
          const char *iname =
              (sc == 3 && g->save.lang) ? shop_help_en[id] : shop_item_name(sc, id);
          label_center(367, 134, iname, white);
          label_center(367, 154, L_m29[1], white);
          snprintf(tmp, sizeof tmp, "%d DP", shop_item_price(sc, id));
          label_center(367, 172, tmp, blue);
          draw_circle_badge(322, 199, 6, 0x1a5f, 0x5fdf, "A");
          label(332, 192, L_words[14], 368, white);
          draw_circle_badge(378, 199, 6, 0x02bf, 0x5fdf, "B");
          label(388, 192, L_words[15], 446, white);
        } else if (unl) {
          for (int l = 0; l < 3; l++) {
            const char *dl = shop_item_desc(sc, id, l);
            if (dl && dl[0])
              label_center(367, 126 + l * 16, dl,
                           stock >= max_s ? muted : white);
          }
          snprintf(tmp, sizeof tmp, "%s %d / %d", L_m29[7], stock, max_s);
          label_center(367, 196, tmp, stock >= max_s ? muted : blue);
        } else {
          label_center(367, 146, L_m29[68], muted);
          snprintf(tmp, sizeof tmp, "%s - / -", L_m29[7]);
          label_center(367, 196, tmp, muted);
        }
      }
      if (shop_cat_sc_cnt[cat] > 1) {
        label(16, 255, "L/R", 46, blue);
        label(48, 255, L_words[12], 116, white);
      }
      label(130, 255, "UP/DN", 180, blue);
      label(182, 255, L_words[5], 246, white);
      label(260, 255, "A", 281, blue);
      label(279, 255, L_words[6], 347, white);
      label(357, 255, "B", 375, blue);
      label(376, 255, L_words[7], 459, white);
    }
    goto draw_popup;
  }

  /* ==================== CHARACTER SELECT (MODULE) ==================== */
  if (mode == MODULE) {
    bool can_up = g->char_sel > 0;
    bool can_dn = g->char_sel < SHOP_CHARS - 1;
    int win = g->char_sel - 1;
    if (win < 0)
      win = 0;
    if (win > SHOP_CHARS - 5)
      win = SHOP_CHARS - 5;
    for (int r = 0; r < 5; r++) {
      int ch = win + r;
      if (ch >= SHOP_CHARS)
        break;
      int y = 73 + r * 33;
      bool act = (ch == g->char_sel);
      part(BAR, 0, 232, 84, 16, 14, y + 3);
      part(BAR, 84, 232, 60, 16, 98, y + 3);
      if (act) {
        box(38, y + 13, 158, 2, 0x5fdf);
        box(196, y + 12, 4, 4, 65535);
        part(BAR, 216, 160, 40, 40, 2, y - 18);
      }
      part(INFO, 230 + (ch % 4) * 24, 12 + (ch / 4) * 24, 24, 24, act ? 10 : 10,
           act ? y - 10 : y - 8);
      label(44, y - 5, L_chars[ch], 200, act ? white : muted);
    }
    draw_scroll_arrows(can_up, can_dn);
    draw_scrollbar(206, 62, 160, win, 5, SHOP_CHARS);
    part(PANEL, 331, 110, 181, 124, 290, 76);
    int ch = g->char_sel;
    int st = shop_char_start[ch], cnt = shop_char_cnt[ch], own = 0;
    for (int i = 0; i < cnt; i++)
      if (save_bit_get(g->save.mod_owned, st + i))
        own++;
    label_center(380, 114, L_chars[ch], white);
    snprintf(tmp, sizeof tmp, "%s %d / %d", L_m29[7], own, cnt);
    label_center(380, 146, tmp, blue);
    char marq[220];
    snprintf(marq, sizeof marq, "%s  A:%s  B:%s  SELECT:%s  C-Pad:%s",
             L_words[5], L_words[26], L_words[7], L_words[32], L_words[33]);
    draw_marquee(marq, anim_ms);
    goto draw_popup;
  }

  /* ==================== MODULE LIST ==================== */
  if (mode == MODULE_LIST) {
    int ch = g->char_sel >= 0 && g->char_sel < SHOP_CHARS ? g->char_sel : 0;
    int st = shop_char_start[ch], cnt = shop_char_cnt[ch];
    int cur = g->mod_list_sel;
    if (cur < 0)
      cur = 0;
    if (cur >= cnt)
      cur = cnt - 1;
    int win = cnt <= 5 ? 0 : cur - 2;
    if (win < 0)
      win = 0;
    if (win > cnt - 5)
      win = cnt - 5;
    for (int r = 0; r < 5 && win + r < cnt; r++) {
      int idx = win + r;
      int mid = st + idx;
      int y = 73 + r * 33;
      bool act = (idx == cur);
      bool own = save_bit_get(g->save.mod_owned, mid);
      part(BAR, 0, 232, 84, 16, 14, y + 3);
      part(BAR, 84, 232, 60, 16, 98, y + 3);
      if (act) {
        box(38, y + 13, 180, 2, 0x5fdf);
        box(218, y + 12, 4, 4, 65535);
        part(BAR, 216, 160, 40, 40, 2, y - 18);
      }
      if (own) {
        label(44, y - 5, shop_mod_name[mid], 218, act ? white : 0xce59);
        if (g->mod_sel == mid + 1)
          draw_set_badge(14, y - 2);
        else if (save_bit_get(g->save.mod_new, mid))
          draw_new_badge(14, y - 2);
      } else {
        draw_lock_icon(18, y - 2);
        label(44, y - 5, L_m29[68], 218, muted);
      }
    }
    draw_scroll_arrows(win > 0, win + 5 < cnt);
    draw_scrollbar(226, 62, 160, win, 5, cnt);
    /* Right module thumbnail card */
    int mid = st + cur;
    bool own = save_bit_get(g->save.mod_owned, mid);
    uint8_t pa = 2, pf = 7;
    if (own)
      shop_item_preview(6 + ch, cur, &pa, &pf);
    Texture *ta = get_lazy_atlas(pa <= 7 ? (int)pa : 2);
    part(PANEL, 331, 110, 181, 124, 290, 50);
    if (ta) {
      unsigned cols = ta->w / 64u;
      if (cols) {
        unsigned sx = (pf % cols) * 64u, sy = (pf / cols) * 64u;
        if (sx + 64u <= ta->w && sy + 64u <= ta->h)
          blit(screen, 240, px(348), py(62), px(64), py(64), ta, (int)sx,
               (int)sy, 64, 64);
      }
    }
    label_center(380, 134, own ? shop_mod_name[mid] : L_m29[68],
                 own ? white : muted);
    if (g->mod_sel == mid + 1)
      label_center(380, 154, "SET", blue);
    char marq[220];
    snprintf(marq, sizeof marq, "%s  A:%s  B:%s  SELECT:%s  C-Pad:%s",
             L_words[5], L_words[26], L_words[7], L_words[32], L_words[33]);
    draw_marquee(marq, anim_ms);
    goto draw_popup;
  }

  /* ==================== HELP ITEM SELECT ==================== */
  if (mode == HELP_SELECT) {
    int cur = g->help_list_sel;
    if (cur < 0)
      cur = 0;
    if (cur >= 5)
      cur = 4;
    for (int i = 0; i < 5; i++) {
      int y = 73 + i * 33;
      bool act = (i == cur);
      int stock = g->save.help_stock[i];
      part(BAR, 0, 232, 84, 16, 14, y + 3);
      part(BAR, 84, 232, 60, 16, 98, y + 3);
      if (act) {
        box(38, y + 13, 198, 2, 0x5fdf);
        box(236, y + 12, 4, 4, 65535);
        part(BAR, 216, 160, 40, 40, 2, y - 18);
        part(BIG, ((i + 1) % 6) * 40, 160, 40, 40, 2, y - 18);
      } else {
        int iu = ((i + 1) % 3) * 24 + 168;
        int iv = ((i + 1) / 3) * 24 + 48;
        part(SMALL, iu, iv, 24, 24, 10, y - 8);
      }
      label(44, y - 5, g->save.lang ? shop_help_en[i] : shop_help_jp[i], 204,
            stock > 0 ? (act ? white : 0xce59) : muted);
      snprintf(tmp, sizeof tmp, "x%d", stock);
      label(210, y - 5, tmp, 240, stock > 0 ? blue : muted);
      if (g->help_equipped == i + 1)
        draw_set_badge(240, y - 3);
    }
    part(PANEL, 331, 110, 181, 124, 290, 76);
    for (int l = 0; l < 3; l++) {
      const char *dl = shop_item_desc(3, cur, l);
      if (dl && dl[0])
        label(306, 106 + l * 16, dl, 456, white);
    }
    snprintf(tmp, sizeof tmp, "%s %d / 9", L_m29[7], g->save.help_stock[cur]);
    label(306, 168, tmp, 456, blue);
    label(19, 255, "UP/DN", 70, blue);
    label(72, 255, L_words[5], 150, white);
    label(260, 255, "A", 281, blue);
    label(279, 255, L_words[6], 347, white);
    label(357, 255, "B", 375, blue);
    label(376, 255, L_words[7], 459, white);
    goto draw_popup;
  }

  /* ==================== OPTIONS (PSP HOME-STYLE 11 ROWS) ==================== */
  if (mode == OPTIONS) {
    int n_opt = OPTION_COUNT;
    int cur = g->option_sel;
    if (cur < 0)
      cur = 0;
    if (cur >= n_opt)
      cur = n_opt - 1;
    int win = cur - 2;
    if (win < 0)
      win = 0;
    if (win > n_opt - 5)
      win = n_opt - 5;
    for (int r = 0; r < 5 && win + r < n_opt; r++) {
      int i = win + r;
      int y = 73 + r * 33;
      bool act = (i == cur);
      part(BAR, 0, 232, 84, 16, 14, y + 3);
      part(BAR, 84, 232, 60, 16, 98, y + 3);
      int ic = i < 5 ? i : 4;
      if (act) {
        box(38, y + 13, 198, 2, 0x5fdf);
        box(236, y + 12, 4, 4, 65535);
        part(BAR, 216, 160, 40, 40, 2, y - 18);
        part(BIG, ic * 40, 120, 40, 40, 2, y - 18);
      } else {
        part(SMALL, ic * 24, 72, 24, 24, 10, y - 8);
      }
      label(44, y - 5, i==OPT_GRAPHICS?"Graphics":i==OPT_FPS?"Frame Limit":L_opt[i], 178, act ? white : muted);
      tmp[0] = 0;
      if (i == 0)
        snprintf(tmp, sizeof tmp, "%d", (int)g->save.pv_bgm_vol / 10);
      else if (i == 1)
        snprintf(tmp, sizeof tmp, "%d", (int)g->save.sys_bgm_vol / 10);
      else if (i == 2)
        snprintf(tmp, sizeof tmp, "%d", (int)g->save.se_vol / 10);
      else if (i == 3)
        snprintf(tmp, sizeof tmp, "%s", g->save.autosave ? "ON" : "OFF");
      else if (i == 4)
        snprintf(tmp, sizeof tmp, "%s", g->save.install_data ? "ON" : "OFF");
      else if (i == 7)
        snprintf(tmp, sizeof tmp, "%+dms", (int)g->save.audio_offset_ms);
      else if (i == 8)
        snprintf(tmp, sizeof tmp, "%s", g->save.no_fail ? "ON" : "OFF");
      else if (i == 9)
        snprintf(tmp, sizeof tmp, "%s", g->save.lang ? "EN" : "JP");
      else if (i == 10)
        snprintf(tmp, sizeof tmp, "%s", g->save.psp_notes ? "PSP" : "3DS");
      else if (i==OPT_GRAPHICS)
        snprintf(tmp,sizeof tmp,"%s",g->graphics==VIDEO_QUALITY?"800x480":
                 g->graphics==VIDEO_PERFORMANCE?"400x240":"3D");
      else if (i==OPT_FPS)
        snprintf(tmp,sizeof tmp,"%d FPS",g->fps60?60:30);
      if (tmp[0])
        label_center(208, y - 5, tmp, act ? blue : muted);
    }
    draw_scroll_arrows(win > 0, win + 5 < n_opt);
    draw_scrollbar(244, 62, 160, win, 5, n_opt);
    part(PANEL, 331, 110, 181, 124, 290, 76);
    static const char *const video_desc[][3]={
      {"STEREO","400x240 per eye","Use the 3D slider."},
      {"PERFORMANCE","400x240 in 2D","Single view"},
      {"QUALITY","800x480 in 2D","2x2 antialiasing"},
      {"FRAME LIMIT","30 or 60 FPS","60 needs more CPU."}};
    const char *const *od = cur==OPT_GRAPHICS ? video_desc[g->graphics] :
        cur==OPT_FPS ? video_desc[VIDEO_COUNT] :
        g->save.lang ? opt_desc_en[cur] : opt_desc_jp[cur];
    int nd = 0;
    while (nd < 3 && od[nd] && od[nd][0])
      nd++;
    int oy0 = 142 - (nd * 15) / 2;
    for (int l = 0; l < nd; l++)
      label(298, oy0 + l * 15, od[l], 467, white);
    label(19, 255, "UP/DN", 68, blue);
    label(68, 255, L_words[5], 136, white);
    label(146, 255, "L/R", 178, blue);
    label(182, 255, L_words[12], 246, white);
    label(260, 255, "A", 281, blue);
    label(279, 255, L_words[6], 347, white);
    label(357, 255, "B", 375, blue);
    label(376, 255, L_words[7], 459, white);
    goto draw_popup;
  }

  /* ==================== EDIT ENTRY MENU ==================== */
  if (mode == EDIT) {
    Texture *eb = get_edit_atlas(2);
    if (eb) {
      blit(screen, 240, 0, py(24), 400, py(230), eb, 0, 24, 480, 230);
      box_alpha(0, 24, 480, 230, 0x0842, 130);
    }
    for (int i = 0; i < 3; i++) {
      int y = 104 + (i - g->edit_sel) * 33;
      bool act = (i == g->edit_sel);
      part(BAR, 0, 232, 84, 16, 14, y + 3);
      part(BAR, 84, 232, 60, 16, 98, y + 3);
      if (act) {
        box(38, y + 13, 158, 2, 0x5fdf);
        box(196, y + 12, 4, 4, 65535);
        part(BAR, 216, 160, 40, 40, 2, y - 18);
        part(BIG, 120, 0, 40, 40, 2, y - 18);
      } else {
        part(SMALL, 72, 0, 24, 24, 10, y - 8);
      }
      label(44, y - 5, L_edit[i], 200, act ? white : muted);
    }
    part(PANEL, 331, 110, 181, 124, 290, 76);
    const char *const *ed =
        g->save.lang ? edit_desc_en[g->edit_sel % 3] : edit_desc_jp[g->edit_sel % 3];
    for (int l = 0; l < 3; l++)
      if (ed[l] && ed[l][0])
        label(306, 114 + l * 15, ed[l], 456, white);
    label(19, 255, "UP/DN", 70, blue);
    label(72, 255, L_words[5], 150, white);
    label(260, 255, "A", 281, blue);
    label(279, 255, L_words[6], 347, white);
    label(357, 255, "B", 375, blue);
    label(376, 255, L_words[7], 459, white);
    goto draw_popup;
  }

  /* ==================== EDIT SONG SELECT ==================== */
  if (mode == EDIT_SELECT) {
    static const char *const em_lbl[3] = {"EDIT MODE", "EDIT PLAY", "EDIT WATCH"};
    static const char *const dl_lbl[4] = {"EASY", "NORMAL", "HARD", "EXTREME"};
    Texture *eb = get_edit_atlas(2);
    if (eb) {
      blit(screen, 240, 0, py(24), 400, py(230), eb, 0, 24, 480, 230);
      box_alpha(0, 24, 480, 230, 0x0842, 145);
    }
    int n = g->songs;
    int win = sel - 2;
    if (win > n - 5)
      win = n - 5;
    if (win < 0)
      win = 0;
    for (int r = 0; r < 5 && win + r < n; r++) {
      int k = win + r;
      int y = 73 + r * 33;
      bool act = (k == sel);
      part(BAR, 0, 232, 84, 16, 14, y + 3);
      part(BAR, 84, 232, 60, 16, 98, y + 3);
      if (act) {
        box(38, y + 13, 212, 2, 0x5fdf);
        box(250, y + 12, 4, 4, 65535);
        part(BAR, 216, 160, 40, 40, 2, y - 18);
        part(BIG, 120, 0, 40, 40, 2, y - 18);
      } else {
        part(SMALL, 72, 0, 24, 24, 10, y - 8);
      }
      label(44, y - 5, k < 37 ? L_songs[k] : "PV", 252, act ? white : muted);
    }
    draw_scroll_arrows(win > 0, win + 5 < n);
    draw_scrollbar(260, 62, 160, win, 5, n);
    part(PANEL, 331, 110, 181, 124, 290, 56);
    label_center(380, 74, em_lbl[g->edit_mode_choice % 3], blue);
    snprintf(tmp, sizeof tmp, "PV %03d  %s", g->pv[sel], dl_lbl[diff]);
    label_center(380, 102, tmp, white);
    if (g->edit_has_custom) {
      box(340, 126, 80, 14, 0x05e8);
      label_center(380, 127, "CUSTOM", white);
    } else {
      label_center(380, 127, "STOCK", muted);
    }
    if (g->edit_msg[0])
      label_center(380, 152, g->edit_msg, 0xffe0);
    label(16, 255, "L/R", 44, blue);
    label(46, 255, dl_lbl[diff], 116, white);
    if (g->edit_has_custom) {
      label(126, 255, "Y", 140, blue);
      label(142, 255, "DEL", 180, 0xf9e6);
    }
    label(260, 255, "A", 281, blue);
    label(279, 255, L_words[6], 347, white);
    label(357, 255, "B", 375, blue);
    label(376, 255, L_words[7], 459, white);
    goto draw_popup;
  }
  if (mode == LINK_MENU) {
    for (int i = 0; i < 5; i++) {
      int y = 73 + i * 33;
      bool act = (i == g->adhoc_sel);
      part(BAR, 0, 232, 84, 16, 14, y + 3);
      part(BAR, 84, 232, 60, 16, 98, y + 3);
      if (act) {
        box(38, y + 13, 186, 2, 0x5fdf);
        box(224, y + 12, 4, 4, 65535);
      }
      label(44, y - 5, L_adhoc[i], 224, act ? white : muted);
    }
    part(PANEL, 331, 110, 181, 124, 290, 76);
    label_center(380, 134, L_m29[73], blue);
    label(19, 255, "UP/DN", 70, blue);
    label(72, 255, L_words[5], 150, white);
    label(260, 255, "A", 281, blue);
    label(279, 255, L_words[6], 347, white);
    label(357, 255, "B", 375, blue);
    label(376, 255, L_words[7], 459, white);
    goto draw_popup;
  }

  /* ==================== PLAY RECORDS ROOT ==================== */
  if (mode == RECORDS) {
    int win = g->rec_sel - 2;
    if (win < 0)
      win = 0;
    if (win > 7 - 5)
      win = 7 - 5;
    for (int r = 0; r < 5; r++) {
      int i = win + r;
      int y = 73 + r * 33;
      bool act = (i == g->rec_sel);
      part(BAR, 0, 232, 84, 16, 14, y + 3);
      part(BAR, 84, 232, 60, 16, 98, y + 3);
      if (act) {
        box(38, y + 13, 178, 2, 0x5fdf);
        box(216, y + 12, 4, 4, 65535);
        part(BAR, 216, 160, 40, 40, 2, y - 18);
      }
      part(SMALL, i * 24, 48, 24, 24, 10, y - 8);
      label(44, y - 5, L_rec[i], 216, act ? white : muted);
    }
    draw_scroll_arrows(win > 0, win + 5 < 7);
    draw_scrollbar(226, 62, 160, win, 5, 7);
    label(19, 255, "UP/DN", 70, blue);
    label(72, 255, L_words[5], 150, white);
    label(260, 255, "A", 281, blue);
    label(279, 255, L_words[6], 347, white);
    label(357, 255, "B", 375, blue);
    label(376, 255, L_words[7], 459, white);
    goto draw_popup;
  }

  /* ==================== PLAY RECORDS SUB ==================== */
  if (mode == RECORDS_SUB) {
    if (g->rec_sub == 0) {
      /* Overall Play Info card (410x180) */
      unsigned clears = 0, perfs = 0, pdiff[4] = {0, 0, 0, 0};
      for (int s = 0; s < g->songs && s < 64; s++) {
        if (g->pv[s] == 97)
          continue;
        for (int d = 0; d < 4; d++) {
          if (g->save.slots[s][d].plays > 0 && g->save.slots[s][d].rank >= 2)
            clears++;
          if (g->save.slots[s][d].plays > 0 && g->save.slots[s][d].rank == 5) {
            perfs++;
            pdiff[d]++;
          }
        }
      }
      int mod_own = 0;
      for (int m = 0; m < SHOP_MODS; m++)
        if (save_bit_get(g->save.mod_owned, m))
          mod_own++;
      int itm_own = 0;
      for (int i = 0; i < SHOP_FLOOR; i++)
        if (g->save.floor_stock[i])
          itm_own++;
      for (int i = 0; i < SHOP_SHELF; i++)
        if (g->save.shelf_stock[i])
          itm_own++;
      for (int i = 0; i < SHOP_WALL; i++)
        if (g->save.wall_stock[i])
          itm_own++;
      unsigned pt = g->save.play_time_sec;
      popup_sized_alpha(28, 34, 19, 6, 232);
      label(44, 42, L_rec[0], 300, blue);
      snprintf(tmp, sizeof tmp, "%03u:%02u:%02u", pt / 3600u, (pt / 60u) % 60u,
               pt % 60u);
      label(62, 62, L_m29[19], 280, white);
      label(318, 62, tmp, 440, white);
      snprintf(tmp, sizeof tmp, "%08u", (unsigned)g->save.cumulative_dp);
      label(62, 78, L_m29[20], 280, white);
      label(318, 78, tmp, 440, white);
      label(62, 94, L_m29[22], 280, white);
      snprintf(tmp, sizeof tmp, "%03u%%", (clears * 100u) / 144u);
      label(318, 94, tmp, 440, blue);
      label(62, 110, L_m29[23], 280, white);
      snprintf(tmp, sizeof tmp, "%03u%%", (unsigned)(itm_own * 100) / 178u);
      label(318, 110, tmp, 440, white);
      label(62, 126, L_m29[24], 280, white);
      snprintf(tmp, sizeof tmp, "%03u%%", (unsigned)(mod_own * 100) / 167u);
      label(318, 126, tmp, 440, white);
      label(62, 142, L_m29[27], 280, white);
      snprintf(tmp, sizeof tmp, "%03u%%", (perfs * 100u) / 144u);
      label(318, 142, tmp, 440, 0xffe0);
      snprintf(tmp, sizeof tmp, "E:%02u%%  N:%02u%%  H:%02u%%  EX:%02u%%",
               (pdiff[0] * 100u) / 36u, (pdiff[1] * 100u) / 36u,
               (pdiff[2] * 100u) / 36u, (pdiff[3] * 100u) / 36u);
      label_center(240, 174, tmp, muted);
      label(357, 255, "B", 375, blue);
      label(376, 255, L_words[7], 459, white);
    } else if (g->rec_sub == 1) {
      int n = g->songs;
      int win = sel - 2;
      if (win > n - 5)
        win = n - 5;
      if (win < 0)
        win = 0;
      for (int r = 0; r < 5 && win + r < n; r++) {
        int k = win + r;
        int y = 73 + r * 33;
        bool act = (k == sel);
        part(BAR, 0, 232, 84, 16, 14, y + 3);
        part(BAR, 84, 232, 60, 16, 98, y + 3);
        if (act) {
          box(38, y + 13, 212, 2, 0x5fdf);
          box(250, y + 12, 4, 4, 65535);
          part(BAR, 216, 160, 40, 40, 2, y - 18);
          part(BIG, 80, 80, 40, 40, 2, y - 18);
        } else
          part(SMALL, 0, 48, 24, 24, 10, y - 8);
        label(44, y - 5, k < 37 ? L_songs[k] : "PV", 252, act ? white : muted);
      }
      draw_scroll_arrows(win > 0, win + 5 < n);
      draw_scrollbar(260, 62, 160, win, 5, n);
      label(260, 255, "A", 281, blue);
      label(279, 255, L_words[6], 347, white);
      label(357, 255, "B", 375, blue);
      label(376, 255, L_words[7], 459, white);
    } else {
      popup_sized_alpha(64, 66, 14, 3, 232);
      label_center(240, 88, L_rec[g->rec_sub % 7], blue);
      label_center(240, 128, L_m29[55], white);
      label(357, 255, "B", 375, blue);
      label(376, 255, L_words[7], 459, white);
    }
    goto draw_popup;
  }

  /* ==================== SONG PLAY INFO (4-DIFF DETAILS) ==================== */
  if (mode == DETAILS) {
    static const char *const dlbl[4] = {"EASY", "NORMAL", "HARD", "EXTREME"};
    popup_sized_alpha(28, 36, 19, 6, 232);
    label_center(240, 56, sel < 37 ? L_songs[sel] : "PV", white);
    label(60, 82, L_m29[28], 190, blue);
    label(200, 82, L_m29[29], 290, blue);
    label(300, 82, L_m29[30], 360, blue);
    label(364, 82, L_m29[31], 440, blue);
    for (int d = 0; d < 4; d++) {
      int ry = 104 + d * 24;
      const SaveSlot *r = &g->save.slots[sel][d];
      label(52, ry, dlbl[d], 116, white);
      snprintf(tmp, sizeof tmp, "%07u", (unsigned)r->score);
      label(118, ry, tmp, 200, white);
      snprintf(tmp, sizeof tmp, "%04u", (unsigned)r->best_combo);
      label(210, ry, tmp, 286, white);
      label(310, ry, r->rank >= 5 ? "P" : r->rank >= 2 ? "C" : "-", 350,
            r->rank >= 5 ? 0xffe0 : r->rank >= 2 ? blue : muted);
      snprintf(tmp, sizeof tmp, "%04u", (unsigned)r->plays);
      label(372, ry, tmp, 440, white);
    }
    label(16, 255, "L/R", 46, blue);
    label(48, 255, L_words[12], 116, white);
    label(357, 255, "B", 375, blue);
    label(376, 255, L_words[7], 459, white);
    goto draw_popup;
  }

  /* ==================== DIVA ROOM SELECT (9 ROOMS) ==================== */
  if (mode == ROOM) {
    for (int r=-1;r<4;r++) {
      int i=g->room_sel+r;
      if (i<0 || i>=SHOP_ROOMS) continue;
      int y=109+r*33;
      bool own=(g->save.room_owned & (1u<<i))!=0;
      part(BAR,0,232,84,16,14,y+3);
      part(BAR,84,232,60,16,98,y+3);
      if (!r) {
        box(38,y+6,107,2,0x5fdf);
        box(145,y+5,4,4,65535);
        part(BAR,216,160,40,40,2,y-19);
      }
      if (own) part(INFO,230+(i%4)*24,12+(i/4)*24,24,24,10,y-11);
      else part(SMALL,216,24,24,24,10,y-11);
      label(45,y-7,own ? L_rooms[i] : "- - - - -",200,r ? muted : white);
    }
    draw_scroll_arrows(g->room_sel>0,g->room_sel+1<SHOP_ROOMS);
    part(PANEL, 331, 110, 181, 124, 290, 76);
    if (g->save.room_owned & (1u << g->room_sel)) {
      snprintf(tmp, sizeof tmp, "%s%s", L_chars[g->room_sel % 9], L_m29[8]);
      label(306, 118, tmp, 456, white);
      label(306, 134, L_m29[9], 456, white);
      if (L_m29[10][0])
        label(306, 150, L_m29[10], 456, white);
    }
    label(19, 255, "UP/DN", 70, blue);
    label(72, 255, L_words[5], 150, white);
    label(260, 255, "A", 281, blue);
    label(279, 255, L_words[6], 347, white);
    label(357, 255, "B", 375, blue);
    label(376, 255, L_words[7], 459, white);
    goto draw_popup;
  }

  /* ==================== DIVA ROOM INSIDE ==================== */
  if (mode == ROOM_INSIDE) {
    if (g->timer_ring) {
      popup_sized_alpha(116,82,8,1,224);
      label_center(240,111,"ALARM",white);
      label_center(240,145,"A: DISMISS",blue);
      return;
    }
    if (g->popup_kind==POPUP_MUSIC_ENTER || g->popup_kind==POPUP_ROOM_TIMER) goto draw_popup;
    if (g->room_sub>=TIMER_SETUP) {
      label(29,23,L_rmenu[g->room_menu_sel],255,white);
      if(g->room_sub==WAKE_LIST) {
        int list[37],n=room_songs(g,list);
        int top=g->room_juke_sel>5 ? g->room_juke_sel-5 : 0;
        room_window(465,58,6,top,n,"Music List");
        for(int r=0;r<6;r++) {
          int k=top+r<n ? list[top+r] : -1;
          room_row(465,58,r,top+r==g->room_juke_sel,(unsigned)k<37 ?
                   (g->pv[k]==97 ? "Ievan Polkka" : L_songs[k]) : "- - - - -");
        }
        label(225,255,"MOVE   L/R:PAGE   A:SET   B:BACK",479,white);
      } else {
        bool wake=g->room_menu_sel==7;
        int x=wake && g->timer_field ? 254 : 223;
        box_alpha(187,68,106,52,0x0021,186);
        part(BAR,196,70,16,16,x-8,68);
        part_flip(BAR,196,70,16,16,x-8,105,true);
        snprintf(tmp,sizeof tmp,"%02d:%02d",wake?g->timer_value/60:g->timer_value,
                 wake?g->timer_value%60:0);
        for(int k=0;k<5;k++) {
          if (k==2) label(237,88,":",250,white);
          else part(NUMBER,(tmp[k]-'0')*10,20,10,16,207+14*k,86);
        }
        popup_sized_alpha(32,132,18,2,172);
        label_center(236,154,L_rmenu[g->room_menu_sel],white);
        label_center(236,177,wake?"Play a song at the selected local time.":
          g->room_menu_sel==5?"Blank the screens and stop audio after the countdown.":
          "Sound an alarm after the countdown.",white);
        label_center(236,197,wake?"Keep the game open in DIVA Room.":
          "Set a delay from 5 to 60 minutes.",white);
        label_center(236,216,wake?"LEFT / RIGHT: HOURS / MINUTES":
          g->room_menu_sel==5?"Press a button to resume.":"Press a button to dismiss.",blue);
        label(146,255,"UP/DOWN:SET   X:CLEAR   A:OK   B:BACK",478,white);
      }
      goto draw_popup;
    }
    if (g->room_view_only || g->room_sub==MUSIC_PLAYER) {
      if (g->room_view_only) {
        part(ROOM_PLAYER,0,0,196,40,3,2);
        int64_t due=g->room_alarm_at;
        if (g->room_sleep_at && (!due || g->room_sleep_at<due)) due=g->room_sleep_at;
        if (due>g->room_now) {
          int remain=(int)(due-g->room_now);
          snprintf(tmp,sizeof tmp,"%s %02d:%02d",due==g->room_sleep_at?"SLEEP":"ALARM",remain/60,remain%60);
          box_alpha(5,42,130,20,0x0021,196);
          label(15,45,tmp,132,white);
        }
        if (g->save.wake_minute_plus_one) {
          int m=g->save.wake_minute_plus_one-1;
          snprintf(tmp,sizeof tmp,"WAKE %02d:%02d",m/60,m%60);
          box_alpha(5,65,130,20,0x0021,196);
          label(15,68,tmp,132,white);
        }
        time_t now=time(NULL);
        struct tm *clock_tm=localtime(&now);
        if (clock_tm && strftime(tmp,sizeof tmp,"%Y/%m/%d  %H:%M:%S",clock_tm))
          label_center(101,15,tmp,white);
      }
      if (g->room_sub==MUSIC_PLAYER) {
        part(ROOM_PLAYER,0,42,371,46,53,204);
        snprintf(tmp,sizeof tmp,"%d / %d : %s",g->room_queue?g->queue_pos+1:1,
                 g->room_queue?g->queue_count:1,(unsigned)g->room_track<37?(g->pv[g->room_track]==97?"Ievan Polkka":L_songs[g->room_track]):"");
        int left=px(238)-label_px_width(tmp)/2;
        label_screen(left<px(64)?px(64):left,py(208),tmp,px(64),px(412),white);
        for (int k=0;k<6;k++) {
          int x=75+56*k;
          if (k==g->transport) part(ROOM_PLAYER,290,20,46,20,x,226);
          if (k==5) {
            for (int col=0;col<18;col++)
              part(ROOM_PLAYER,275-col,0,1,20,x+14+col,226);

          } else {
            int u=k==4?(g->room_play&&!g->room_paused?244:198):198+46*k;
            if (k==0 && g->room_repeat) u=336;
            if (k==3 && g->room_paused) u=382;
            part(ROOM_PLAYER,u,(k==4 || (k==0&&g->room_repeat))?20:0,46,20,x,226);
          }
        }
      }
      label(186,255,"C-PAD:CAM",276,white);
      label(282,255,g->room_view_only?"X:MENU":"L/R:SKIP",365,white);
      label(371,255,"B:BACK",470,white);
      goto draw_popup;
    }
    if (g->room_sub==0) {
      int top=g->room_menu_sel==7?1:0;
      room_window(206,42,7,top,8,g->save.lang?"Room Menu":"\203\213\201\133\203\200\203\201\203\152\203\205\201\133");
      for (int r=0;r<7;r++)
        room_row(206,42,r,top+r==g->room_menu_sel,L_rmenu[top+r]);
    } else if (g->room_sub==MUSIC_MENU) {
      static const char *const en[]={"Play Music","Play Playlist","Create / Edit Playlist","Delete Playlist","Back"};
      static const char *const jp[]={"\212\171\213\310\201\105\202\154\202\157\202\122\215\304\220\266","\203\166\203\214\203\103\203\212\203\130\203\147\225\322\217\127\201\105\215\304\220\266","\203\166\203\214\203\103\203\212\203\130\203\147\215\354\220\254","\203\166\203\214\203\103\203\212\203\130\203\147\215\355\217\234","\226\337\202\351"};
      room_window(218,58,6,0,5,g->save.lang?"Menu":"\203\201\203\152\203\205\201\133");
      for(int r=0;r<6;r++)
        room_row(218,58,r,r==g->music_menu,r==5?"":(g->save.lang?en:jp)[r]);
    } else if (g->room_sub==MUSIC_LIST || g->room_sub==MUSIC_EDIT) {
      int list[37], n=room_songs(g,list);
      int top=g->room_juke_sel>5?g->room_juke_sel-5:0;
      room_window(465,58,6,top,n,g->save.lang?"Music List":"\203\176\203\205\201\133\203\127\203\142\203\116\203\212\203\130\203\147");
      label(31,23,g->room_sub==MUSIC_EDIT?"Playlist":g->save.lang?"Play Music":"\212\171\213\310\215\304\220\266",180,white);
      for (int r=0;r<6;r++) {
        int k=top+r<n?list[top+r]:-1;
        room_row(465,58,r,top+r==g->room_juke_sel,(unsigned)k<37?(g->pv[k]==97?"Ievan Polkka":L_songs[k]):"- - - - -");
        if (g->room_sub==MUSIC_EDIT && k>=0)
          for (int q=0;q<g->queue_count;q++) if(g->queue[q]==k) {
            snprintf(tmp,sizeof tmp,"%02d",q+1);
            label(410,104+r*20,tmp,440,white);
          }
      }
    } else if (g->room_sub == 5) {
      /* Visual Library: show load_NN.png preview */
      popup_sized_alpha(64, 40, 14, 5, 232);
      snprintf(tmp, sizeof tmp, "%s  %02d / 32", L_rmenu[4], g->visual_sel + 1);
      label_center(240, 62, tmp, white);
      label_center(240, 118, L_m29[74], blue);
      label(19, 255, "L/R", 52, blue);
      label(54, 255, L_words[12], 124, white);
      label(357, 255, "B", 375, blue);
      label(376, 255, L_words[7], 459, white);
    } else if (g->room_sub == 1 || g->room_sub == 2) {
      bool layout = g->room_sub == 1;
      int cat = g->room_item_cat % 3;
      int count = layout ? SHOP_THEMES : cat==0 ? SHOP_FLOOR : cat==1 ? SHOP_SHELF : SHOP_WALL;
      int cursor = layout ? g->room_theme_sel : g->room_item_sel;
      int top = cursor>6 ? cursor-6 : 0;
      room_window(262,42,7,top,count,layout?L_rmenu[0]:L_stabs[cat]);
      for (int r=0;r<7 && top+r<count;r++) {
        int id=top+r;
        int stock=layout ? !!(g->save.theme_owned & (1u<<id)) :
                  save_shop_item_stock(&g->save,cat,id);
        const char *name=layout?shop_theme_name[id]:shop_item_name(cat,id);
        room_row(262,42,r,id==cursor,stock?name:"- - - - -");
        if (layout && id==g->save.room_theme[g->room_sel%9])
          draw_set_badge(12,88+r*20);
        if (!layout && stock) {
          snprintf(tmp,sizeof tmp,"x%d",stock);
          label(208,88+r*20,tmp,242,blue);
        }
      }
    } else if (g->room_sub == 4) {
      int list[36], count=career_list(g,list), cursor=0;
      for (int i=0;i<count;i++) if(list[i]==sel) cursor=i;
      int top=cursor>5?cursor-5:0;
      room_window(465,58,6,top,count,L_rmenu[3]);
      for (int r=0;r<6 && top+r<count;r++) {
        int k=list[top+r];
        room_row(465,58,r,k==sel,(unsigned)k<37?L_songs[k]:"PV");
      }
    }
    if (g->room_sub!=5)
      label(g->room_sub==MUSIC_LIST || g->room_sub==MUSIC_EDIT ? 236 : 314,255,
            g->room_sub==MUSIC_LIST || g->room_sub==MUSIC_EDIT ?
            "MOVE   L/R:PAGE   A:OK   B:BACK" : "MOVE   A:OK   B:BACK",478,white);
    goto draw_popup;
  }

  /* ==================== MENU / MENU_DIFF sub-header pill ==================== */
  if (mode == MENU || mode == MENU_DIFF) {
    part(BAR, 160, 200, 30, 13, 6, 25);
    for (int i = 0; i < 6; i++)
      part(BAR, 190, 200, 14, 13, 36 + i * 14, 25);
    part(BAR, 204, 200, 38, 13, 120, 25);
    label(36, 24, L_words[0], 222, white);
  }
  /* ==================== RHYTHM / EXTRA ==================== */
  if (mode == RHYTHM || mode == EXTRA) {
    const int ids[] = {22, 0, 23};
    for (int i = 0; i < 3; i++) {
      int y = 104 + (i - g->rhythm_sel) * 33;
      part(BAR, 0, 232, 84, 16, 14, y + 3);
      part(BAR, 84, 232, 60, 16, 98, y + 3);
      if (i == g->rhythm_sel) {
        part(BAR, 216, 160, 40, 40, 2, y - 18);
        part(BIG, 80, 80, 40, 40, 2, y - 18);
      } else
        part(SMALL, 24 * (i + 1), 48, 24, 24, 10, y - 8);
      label(44, y - 5, L_words[ids[i]], 168,
            i == g->rhythm_sel ? white : muted);
    }
    if (mode == EXTRA) {
      popup_sized_alpha(100, 75, 10, 1, 232);
      label_center(240, 96, L_words[23], white);
      label_center(240, 128, L_m29[55], blue);
    }
    label(284, 255, "A", 300, blue);
    label(302, 255, L_words[6], 350, white);
    label(364, 255, "B", 380, blue);
    label(382, 255, L_words[7], 470, white);
    goto draw_popup;
  }

  /* ==================== HOME / MENU / MENU_DIFF / NOTES ==================== */
  bool is_fp = (mode == MENU || mode == MENU_DIFF);
  int order[36], cursor = 0;
  int count = is_fp ? career_rows(g, order) : mode == NOTES ? g->songs : HOME_COUNT;
  if (is_fp)
    for (int i = 0; i < count; i++)
      if (order[i] == sel)
        cursor = i;
  if (mode==MENU && g->locked_row>0 && g->locked_row<=count)
    cursor=g->locked_row-1;
  if (!count)
    goto draw_popup;
  static const uint8_t home_icon[HOME_COUNT] = {0, 1, 2, 8, 6, 3, 7, 5, 4, 9};
  bool can_up = false, can_dn = false;
  if (is_fp) {
    int win = cursor - 1;
    if (win < 0)
      win = 0;
    int vis = count < 5 ? count : 5;
    if (win > count - vis) win = count - vis;
    can_up = win > 0;
    can_dn = win + vis < count;
    for (int row = 0; row < vis; row++) {
      int idx = win + row;
      int k = order[idx];
      bool act = (idx == cursor);
      int y = 76 + row * 33;
      part(BAR, 0, 232, 84, 16, 14, y + 3);
      part(BAR, 84, 232, 60, 16, 98, y + 3);
      if (k<0) {
        if (act) {
          part(BAR,216,160,40,40,2,y-18);
          part(BIG,40,80,40,40,2,y-18);
          box(38,y+9,81,2,blue);
          box(119,y+8,4,4,white);
        } else part(SMALL,216,24,24,24,10,y-8);
        label(47,y-5,"- - - - -",274,act?white:muted);
        continue;
      }
      const char *name=k<37 ? L_songs[k] : "PV";
      if (act) {
        int end=52+(label_px_width(name)*6+4)/5;
        if (end>278) end=278;
        box(38, y + 9, end-38, 2, 0x5fdf);
        box(end, y + 8, 4, 4, 65535);
        part(BAR, 216, 160, 40, 40, 2, y - 18);
        part(BIG, 80, 80, 40, 40, 2, y - 18);
      } else
        part(SMALL, 0, 48, 24, 24, 10, y - 8);
      label(46, y - 5, name, 283, act ? white : muted);
    }
    part_flip(BAR,can_up ? 196 : 212,70,16,16,14,48,false);
    part_flip(BAR,can_dn ? 196 : 212,70,16,16,13,226,true);
    const SaveSlot *slot = &g->save.slots[sel][diff];
    part(PANEL, 0, 0, 187, 214, 288, 45);
    part(PANEL, 187, 0, 169, 109, 296, 41);
    if (order[cursor]<0) {
      part(INFO, 0, 0, 128, 64, 312, 59);
      label_center(376,154,"BPM ---",muted);
      label(14,255,L_words[5],180,white);
      label(354,255,"B",371,blue);
      label(376,255,L_words[7],475,white);
      goto draw_popup;
    }
    if (sel < 37) {
      Texture *t = thumbs + (sel >= 32);
      int cols = t->w / 128;
      tile(t, sel % cols * 128, (sel % 32) / cols * 64, 128, 64, 312, 59);
    }
    if (mode == MENU) {
      snprintf(tmp, sizeof tmp, "BPM %u", song_bpm(sel));
      label_center(376, 154, tmp, white);
      static const char *const dlbl[4] = {"EASY", "NORMAL", "HARD", "EXTREME"};
      int open_d[4], nd = 0;
      for (int d = 0; d < 4; d++)
        if (diff_unlocked(g, sel, d))
          open_d[nd++] = d;
      int dy = nd <= 2 ? 18 : 14;
      for (int ri = 0; ri < nd; ri++) {
        int d = open_d[ri];
        int ry = 172 + ri * dy;
        label(294, ry, dlbl[d], 342, white);
        box(340, ry + 5, 5, 2, 0xfd20);
        draw_stars_10(348, ry, song_stars(sel, d));
      }
    } else {
      if (slot->plays > 0) {
        unsigned r = slot->rank < 6 ? 5 - slot->rank : 5;
        part(INFO, 0, 128 + (int)r * 15, 68, 15, 342, 146);
        if (slot->rank >= 2)
          part(INFO, slot->rank >= 3 ? 100 : 164, 72, 64, 56, 412, 146);
      } else {
        part(INFO, 230, 0, 102, 12, 342, 148);
      }
      label(306, 165, L_words[1], 392, white);
      if (g->pv[sel] == 97)
        label(392, 165, "-------", 466, muted);
      else {
        snprintf(tmp, sizeof tmp, "%07u", (unsigned)slot->score);
        label(392, 165, tmp, 466, white);
      }
      snprintf(tmp, sizeof tmp, "BPM %u", song_bpm(sel));
      label_center(376, 181, tmp, white);
      draw_stars_10(318, 195, song_stars(sel, diff));
      int open_d[4], nd = 0;
      for (int d = 0; d < 4; d++)
        if (diff_unlocked(g, sel, d))
          open_d[nd++] = d;
      /* Authentic 43px pitch from EBOOT 0x003fa624 */
      static const int dx_tbl[4][4] = {{351, 0, 0, 0},
                                       {330, 373, 0, 0},
                                       {308, 351, 394, 0},
                                       {287, 330, 373, 416}};
      int row_i = nd >= 1 && nd <= 4 ? nd - 1 : 0;
      for (int ri = 0; ri < nd; ri++) {
        int d = open_d[ri];
        int bx = dx_tbl[row_i][ri] - 26;
        if (d == diff) {
          part(PANEL, 260, 235, 52, 21, bx, 210);
          part(PANEL, d * 52, 235, 52, 21, bx, 210);
        } else {
          part(PANEL, d * 52, 214, 52, 21, bx, 210);
        }
      }
    }
    /* ITEM label + equipped Help Item badge (home_item_00..04 or dashes) */
    part(INFO, 276, 84, 28, 12, 302, 233);
    if (g->help_equipped >= 1 && g->help_equipped <= 5) {
      int hi = g->help_equipped - 1;
      if (hi < 3)
        part(INFO, 128, hi * 12, 102, 12, 336, 233);
      else
        part(INFO, 97, 128 + (hi - 3) * 12, 128, 12, 336, 233);
    } else {
      part(INFO, 230, 0, 102, 12, 336, 233);
    }
    /* ACHIEVEMENT % positioned cleanly BELOW header bar with dark backing */
    unsigned pct = song_achievement_pct(g);
    part(NUMBER, 0, 0, 208, 20, 272, 24);
    part(NUMBER, 114, 36, 46, 14, 368, 27);
    if (pct >= 100u) {
      part(NUMBER, 80, 36, 34, 14, 420, 27);
    } else {
      if (pct >= 10u)
        part(NUMBER, (int)(pct / 10u) * 8, 36, 8, 14, 424, 27);
      part(NUMBER, (int)(pct % 10u) * 8, 36, 8, 14, 432, 27);
      part(NUMBER, 187, 36, 7, 14, 443, 27);
    }
    menu_controls(g,mode,anim_ms);
    goto draw_popup;
  } else if (mode == NOTES) {
    /* Authentic Project DIVA Extend Edit Mode over LIVE 3D PV stage */
    static const char *const tool_nm[4] = {"TARGET", "MOVE", "TYPE", "PV/BPM"};
    static const char *const kbtn = "XABY";
    Texture *e3 = get_edit_atlas(0); /* edit_base_03.png (heap lazy) */
    Texture *e4 = get_edit_atlas(1); /* edit_base_04.png (heap lazy) */
    int bpm = (g->edit_bpm >= 60 && g->edit_bpm <= 300) ? g->edit_bpm : 120;
    int beat_us = 60000000 / bpm;
    int snap_div = g->edit_snap == 0 ? 4 : g->edit_snap == 1 ? 2 : 1;
    int snap_us = beat_us / snap_div;
    if (snap_us < 10000)
      snap_us = 10000;
    int cur_t = g->edit_cursor_us;
    if (cur_t < 0)
      cur_t = 0;
    if (cur_t > 600000000)
      cur_t = 600000000;
    int half_win = 1500000;
    int bar = cur_t / (beat_us * 4) + 1;
    int beat = (cur_t / beat_us) % 4 + 1;
    /* Subtle translucent safe-zone grid over live 3D PV (never hides Miku!) */
    if (e3 && e3->w >= 433 && e3->h >= 169) {
      blit(screen, 240, px(24), py(26), px(432), py(128), e3, 0, 0, 433, 169);
    } else {
      box(24, 26, 432, 1, 0x5fdf);
      box(24, 154, 432, 1, 0x5fdf);
      box(24, 26, 1, 128, 0x5fdf);
      box(455, 26, 1, 128, 0x5fdf);
    }
    /* Scaled stage target icons + trajectory preview for selected note */
    for (unsigned i = 0; i < g->chart.count && i < 1024u; i++) {
      const Note *nt = &g->chart.notes[i];
      int dt = nt->hit - cur_t;
      if (dt < -half_win || dt > half_win)
        continue;
      int sx = px(28 + (nt->x * 424) / 400);
      int sy = py(32 + (nt->y * 116) / 240);
      if (sx < 10)
        sx = 10;
      if (sx > 390)
        sx = 390;
      if (sy < 26)
        sy = 26;
      if (sy > 130)
        sy = 130;
      int k = nt->kind & 3;
      bool sel_n = ((int)i == g->note_index);
      if (sel_n) {
        /* Draw approach trajectory preview dots for selected note */
        float ang = nt->angle * 0.017453293f;
        float sn = sinf(ang), cs = cosf(ang);
        for (int s = 1; s <= 10; s++) {
          int tx, ty;
          note_pos_sc(*nt, (float)s * 0.1f, sn, cs, &tx, &ty);
          int dx = px(28 + (tx * 424) / 400);
          int dy = py(32 + (ty * 116) / 240);
          if (dx >= 8 && dx < 392 && dy >= 22 && dy < 138) {
            box(dx * 480 / 400, dy * 272 / 240, 3, 3, 0x5fdf);
          }
        }
        if (e3 && e3->w >= 426 && e3->h >= 231) {
          blit(screen, 240, sx - 14, sy - 14, 28, 28, e3, 364, 169, 62, 62);
        } else {
          blit(screen, 240, sx - 12, sy - 10, 24, 20, &atl[EDIT_FRAME], 186, 78,
               29, 24);
        }
      }
      editor_key(sx,sy,nt->kind,g->save.psp_notes);
      if (sel_n) {
        static const char *const kt[4] = {"N", "D", "H", "R"};
        int kti = nt->release ? 3 : nt->kind >= 8 ? 2 : nt->kind >= 4 ? 1 : 0;
        if (g->save.psp_notes) {
          static const char *const types[]={"NORM","DBL","HOLD","REL"};
          snprintf(tmp,sizeof tmp,"%s",types[kti]);
        } else snprintf(tmp, sizeof tmp, "%c%s", kbtn[k], kt[kti]);
        int ly = sy < 44 ? sy + 12 : sy - 20;
        label_screen(sx - label_px_width(tmp)/2, ly, tmp, 0, 400, 0xffe0);
      }
    }
    /* Bottom timeline drawer (ed04_panl_blbg + ed02_panl_bcbk/wlin) */
    if (e4 && e4->w >= 480 && e4->h >= 78)
      blit(screen, 240, 0, py(158), 400, py(78), e4, 0, 0, 480, 78);
    else
      box_alpha(0, 158, 480, 78, 0x0842, 160);
    part(EDIT_KEYS, 0, 166, 460, 70, 10, 160);
    part(EDIT_KEYS, 0, 96, 460, 70, 10, 160);
    /* Mini song scrubber (ed04_nsld_base) */
    int song_dur = g->chart.duration > 1000000 ? g->chart.duration : 120000000;
    if (e4 && e4->w >= 370 && e4->h >= 92) {
      blit(screen, 240, px(62), py(232), px(356), py(14), e4, 0, 78, 356, 14);
      int pos_x = px(62 + (int)(((int64_t)cur_t * 350) / song_dur));
      if (pos_x > px(412))
        pos_x = px(412);
      box(pos_x * 480 / 400, 232, 3, 12, 0xffe0);
      for (unsigned i = 0; i < g->chart.event_count && i < MAX_PV_EVENTS; i++) {
        PvEvent ev = g->chart.events[i];
        int ex = 62 + (int)(((int64_t)ev.time * 350) / song_dur);
        if (ex >= 62 && ex <= 414) {
          if (ev.kind == EV_CHANCE)
            blit(screen, 240, px(ex), py(235), 2, py(7), e4, 368, 78, 2, 7);
          else if (ev.kind == EV_CAMERA)
            blit(screen, 240, px(ex), py(235), 2, py(7), e4, 366, 78, 2, 7);
        }
      }
    }
    /* BPM-aligned measure/beat vertical ticks */
    int t_start = cur_t - half_win;
    int first_tick = (t_start >= 0) ? (t_start / snap_us) * snap_us : 0;
    if (first_tick < t_start)
      first_tick += snap_us;
    for (int tk = first_tick; tk <= cur_t + half_win; tk += snap_us) {
      int tx = 24 + (int)(((int64_t)(tk - t_start) * 432) / (2 * half_win));
      if (tx >= 20 && tx <= 460) {
        bool is_bar = (tk % (beat_us * 4)) < snap_us;
        bool is_beat = (tk % beat_us) < snap_us;
        box(tx, 166, 1, is_bar ? 58 : is_beat ? 36 : 16,
            is_bar ? 0x5fdf : is_beat ? 0xce59 : 0x39e7);
      }
    }
    part(EDIT_KEYS, 444, 0, 8, 70, 236, 160); /* Behind the selected note. */
    /* Inset 27x22 note icons inside lane [24..456] */
    for (unsigned i = 0; i < g->chart.count && i < 1024u; i++) {
      const Note *nt = &g->chart.notes[i];
      int dt = nt->hit - cur_t;
      if (dt < -half_win || dt > half_win)
        continue;
      int tx = 24 + (int)(((int64_t)(nt->hit - t_start) * 432) / (2 * half_win));
      if (tx < 24)
        tx = 24;
      if (tx > 456)
        tx = 456;
      int ty = nt->release ? 198 : 176;
      if ((int)i == g->note_index) {
        // The stock selection tile includes a music glyph. Keep only its rim.
        box(tx-13,ty,27,22,0x5fdf);
        box(tx-11,ty+2,23,18,0x0844);
      }
      editor_key(px(tx),py(ty+11),nt->kind,g->save.psp_notes);
    }
    /* Playhead cursor line (ed02_trgt_rlin) + arrow (ed01_mrkr_arow) */
    part(EDIT_FRAME, 255, 102, 10, 16, 235, 148);
    /* Header status strip */
    box_alpha(4, 24, 472, 16, 0x0842, 200);
    snprintf(tmp, sizeof tmp, "%s B%03d:%d %dBPM 1/%d %s %u/1024%s",
             tool_nm[g->edit_sub & 3], bar, beat, bpm, snap_div,
             g->edit_playing ? "PLAY" : "STOP", (unsigned)g->chart.count,
             g->edit_dirty ? "*" : "");
    label(10, 25, g->edit_msg[0] ? g->edit_msg : tmp, 470,
          g->edit_msg[0] ? 0xffe0 : white);
    if (g->edit_sub == 0)
      label(8, 255, "LR:SCRB UD:N A:+ X:- Y:SAV L:SNP R:TL SEL:PLY ST:TST B:EX",
            474, blue);
    else if (g->edit_sub == 1)
      label(8, 255, "DPAD:XY  X/Y:ANG  L/R:TOOL  SEL:PLAY  B:TARGET", 474, blue);
    else if (g->edit_sub == 2)
      label(8, 255, "X/A/B/Y:BTN  L:NRM/DBL/HLD  R:TOOL  SEL:PLAY", 474, blue);
    else
      label(8, 255, "UD:BPM  LR:CAM  A:CHANCE  L/R:TOOL  B:TARGET", 474, blue);
    goto draw_popup;
  } else {
    /* HOME */

    can_up = g->home_sel > 0;
    can_dn = g->home_sel < count - 1;
    for (int i = -1; i < 4; i++) {
      int k = g->home_sel + i;
      if (k < 0 || k >= count)
        continue;
      int y = 106 + i * 33;
      part(BAR, 0, 232, 84, 16, 14, y + 3);
      part(BAR, 84, 232, 60, 16, 98, y + 3);
      int ic = home_icon[k];
      if (i == 0) {
        box(38, y + 13, 158, 2, 0x5fdf);
        box(196, y + 12, 4, 4, 65535);
        part(BAR, 216, 160, 40, 40, 2, y - 18);
        part(BIG, (ic % 6) * 40, (ic / 6) * 40, 40, 40, 2, y - 18);
      } else
        part(SMALL, ic * 24, 0, 24, 24, 10, y - 8);
      label(44, y - 5, L_home[k], 200, i ? muted : white);
    }
    draw_scroll_arrows(can_up, can_dn);

    part(PANEL, 331, 110, 181, 124, 290, 76);
    const char *const *dlines =
        g->save.lang ? home_desc_en[g->home_sel] : home_desc[g->home_sel];
    int nd = 0;
    while (nd < 4 && dlines[nd] && dlines[nd][0])
      nd++;
    int line_h = 15;
    /* Vertically center inside home_panl_inf opaque bounds y=86..199 (mid=142) */
    int y0 = 142 - (line_h * nd) / 2;
    for (int i = 0; i < nd; i++)
      label(306, y0 + i * line_h, dlines[i], 454, white);
    if (g->home_sel == HOME_SAVE && g->manual_save)
      label(306, y0 + nd * line_h + 6,
            g->manual_save == 1 ? L_words[24] : L_words[25], 454, blue);
    menu_controls(g,mode,anim_ms);
  }

draw_popup:
  if (g->popup_kind != POPUP_NONE) {
    box_alpha(0, 0, 480, 272, 0x0000, 150);
    bool yesno = false;
    const char *pl[6] = {NULL, NULL, NULL, NULL, NULL, NULL};
    int np = 0;
    switch (g->popup_kind) {
    case POPUP_SHOP_NEW:
      pl[np++] = L_m29[5];
      pl[np++] = L_m29[6];
      break;
    case POPUP_SHOP_EXIT:
      pl[np++] = L_m29[4];
      yesno = true;
      break;
    case POPUP_HOME_GO:
      pl[np++] = g->popup_arg == 3 ? L_m29[45]
                 : g->popup_arg == 4 ? L_m29[46]
                                     : L_m29[47];
      yesno = true;
      break;
    case POPUP_HOME_TITLE:
      pl[np++] = L_m29[48];
      pl[np++] = L_m29[49];
      pl[np++] = L_m29[50];
      yesno = true;
      break;
    case POPUP_SAVE_CONFIRM:
      pl[np++] = L_m29[51];
      yesno = true;
      break;
    case POPUP_HOME_SAVE_OK:
      pl[np++] = L_words[24];
      break;
    case POPUP_HOME_SAVE_FAIL:
      pl[np++] = L_words[25];
      break;
    case POPUP_MUSIC_ENTER:
      pl[np++] = g->save.lang?"Use Music Box?":"\203\176\203\205\201\133\203\127\203\142\203\116\203\173\203\142\203\116\203\130\202\360\216\147\227\160\202\265\202\334\202\267\201\102";
      yesno=true;
      break;
    case POPUP_MUSIC_DELETE:
      pl[np++] = g->save.lang?"Delete playlist?":"\203\166\203\214\203\103\203\212\203\130\203\147\202\360\215\355\217\234\202\265\202\334\202\267\201\102";
      yesno=true;
      break;
    case POPUP_ROOM_ENTER:
      snprintf(tmp, sizeof tmp, "%s", L_rooms[g->room_sel % 9]);
      pl[np++] = tmp;
      pl[np++] = L_m29[11];
      yesno = true;
      break;
    case POPUP_ROOM_EXIT:
      pl[np++] = L_m29[12];
      yesno = true;
      break;
    case POPUP_REC_EXIT:
      pl[np++] = L_m29[17];
      pl[np++] = L_m29[18];
      yesno = true;
      break;
    case POPUP_OPT_AUTOSAVE_ON:
      pl[np++] = L_m29[34];
      pl[np++] = L_m29[35];
      pl[np++] = L_m29[36];
      pl[np++] = L_m29[37];
      break;
    case POPUP_OPT_NO_SYS:
      pl[np++] = L_m29[38];
      pl[np++] = L_m29[39];
      break;
    case POPUP_OPT_INSTALL_MISS:
      pl[np++] = L_m29[40];
      pl[np++] = L_m29[41];
      break;
    case POPUP_OPT_IMPORT:
      pl[np++] = L_m29[32];
      yesno = true;
      break;
    case POPUP_OPT_TRANSFER:
      pl[np++] = L_m29[33];
      yesno = true;
      break;
    case POPUP_EDIT_GO:
      pl[np++] = g->popup_arg == 0 ? L_m29[42]
                 : g->popup_arg == 1 ? L_m29[43]
                                     : L_m29[44];
      yesno = true;
      break;
    case POPUP_ADHOC_NA:
      pl[np++] = L_m29[73];
      break;
    case POPUP_DEFAULT_CHAR:
      pl[np++] = L_m29[14];
      pl[np++] = L_m29[15];
      pl[np++] = L_m29[16];
      break;
    case POPUP_ROOM_TIMER:
      pl[np++] = L_rmenu[g->room_menu_sel];
      yesno = true;
      break;
    case POPUP_ROOM_GIFT_OK:
      pl[np++] = L_m29[54];
      break;
    case POPUP_DATA_DONE:
      pl[np++] = L_m29[62];
      pl[np++] = L_m29[63];
      break;
    case POPUP_EDIT_SAVE_EXIT:
      pl[np++] = "SAVE CHANGES BEFORE EXIT?";
      yesno = true;
      break;
    default:
      break;
    }
    int maxw = 0;
    for (int i = 0; i < np; i++) {
      int w = label_px_width(pl[i]);
      if (w > maxw)
        maxw = w;
    }
    int cols = 4;
    while (cols < 18 && (120 + cols * 16 - 24) * 5 / 6 < maxw)
      cols++;
    int rows = np > 2 ? np - 1 : 1;
    int pw = 120 + cols * 16, ph = 92 + rows * 16;
    int px0 = (480 - pw) / 2, py0 = (272 - ph) / 2;
    popup_sized_alpha(px0, py0, cols, rows, 238);
    int ybase = py0 + 24;
    for (int i = 0; i < np; i++)
      label_center(240, ybase + i * 17, pl[i], white);
    int by = py0 + ph - 26;
    if (yesno) {
      draw_circle_badge(194, by + 6, 6, 0x1a5f, 0x5fdf, "A");
      label(204, by - 1, L_words[14], 248, white);
      draw_circle_badge(256, by + 6, 6, 0x02bf, 0x5fdf, "B");
      label(266, by - 1, L_words[15], 320, white);
    } else {
      draw_circle_badge(224, by + 6, 6, 0x1a5f, 0x5fdf, "A");
      label(234, by - 1, L_words[21], 290, white);
    }
  }
}
static int boot_cached = -1;
static uint16_t boot_img[400 * 240];
void art_close(void) {
  for (int i=0;i<4;i++) tex_free(&arrival[i]);
  for (unsigned i = 0; i < ATLAS_COUNT; i++)
    tex_free(atl + i);
  tex_free(thumbs);
  tex_free(thumbs + 1);
  tex_free(&sprite);
  tex_free(&pv_start_tex);
  tex_free(&pointer);
  tex_free(&tgt_glow);
  tex_free(&tgt_ring);
  tex_free(&tgt_arrow);
  tex_free(&load_base);
  for (int i = 0; i < 4; i++)
    tex_free(&line_btn[i]);
  if (data.file)
    cpk_close(&data);
  art_free_thumb();
  art_free_edit();
  memset(lazy_entries, 0, sizeof lazy_entries);
  selected = 0;
  boot_cached = -1;
}
static float sd_seg(float px0, float py0, float ax, float ay, float bx,
                    float by) {
  float vx = bx - ax, vy = by - ay, wx = px0 - ax, wy = py0 - ay;
  float len2 = vx * vx + vy * vy;
  float t = len2 > 1e-6f ? (wx * vx + wy * vy) / len2 : 0.f;
  t = t < 0.f ? 0.f : (t > 1.f ? 1.f : t);
  float dx = px0 - (ax + vx * t), dy = py0 - (ay + vy * t);
  return sqrtf(dx * dx + dy * dy);
}
static float glyph_dist(int k, float x, float y) {
  /* Centered around (0,0), half-height ~5.2 px; returns distance to strokes */
  if (k == 0) { /* X */
    float d1 = sd_seg(x, y, -3.6f, -4.6f, 3.6f, 4.6f);
    float d2 = sd_seg(x, y, 3.6f, -4.6f, -3.6f, 4.6f);
    return d1 < d2 ? d1 : d2;
  } else if (k == 1) { /* A */
    float d1 = sd_seg(x, y, -3.8f, 4.6f, 0.f, -4.6f);
    float d2 = sd_seg(x, y, 0.f, -4.6f, 3.8f, 4.6f);
    float d3 = sd_seg(x, y, -2.2f, 1.4f, 2.2f, 1.4f);
    float m = d1 < d2 ? d1 : d2;
    return m < d3 ? m : d3;
  } else if (k == 2) { /* B */
    float d1 = sd_seg(x, y, -3.0f, -4.6f, -3.0f, 4.6f);
    float d2 = sd_seg(x, y, -3.0f, -4.6f, 2.0f, -4.6f);
    float d3 = sd_seg(x, y, -3.0f, 0.f, 2.4f, 0.f);
    float d4 = sd_seg(x, y, -3.0f, 4.6f, 2.4f, 4.6f);
    float d5 = sd_seg(x, y, 2.0f, -4.6f, 3.2f, -2.3f);
    float d6 = sd_seg(x, y, 3.2f, -2.3f, 2.0f, 0.f);
    float d7 = sd_seg(x, y, 2.4f, 0.f, 3.6f, 2.3f);
    float d8 = sd_seg(x, y, 3.6f, 2.3f, 2.4f, 4.6f);
    float m = d1;
    if (d2 < m)
      m = d2;
    if (d3 < m)
      m = d3;
    if (d4 < m)
      m = d4;
    if (d5 < m)
      m = d5;
    if (d6 < m)
      m = d6;
    if (d7 < m)
      m = d7;
    if (d8 < m)
      m = d8;
    return m;
  } else { /* Y */
    float d1 = sd_seg(x, y, -3.6f, -4.6f, 0.f, 0.f);
    float d2 = sd_seg(x, y, 3.6f, -4.6f, 0.f, 0.f);
    float d3 = sd_seg(x, y, 0.f, 0.f, 0.f, 4.6f);
    float m = d1 < d2 ? d1 : d2;
    return m < d3 ? m : d3;
  }
}
static inline uint32_t pack_rgba(unsigned r, unsigned g, unsigned b,
                                 unsigned a) {
  return ((r > 255 ? 255 : r) << 24) | ((g > 255 ? 255 : g) << 16) |
         ((b > 255 ? 255 : b) << 8) | (a > 255 ? 255 : a);
}
static void bake_badges(void) {
  /* PSP button palettes from target.igb (X=mint, A=pink, B=blue, Y=magenta) */
  static const uint8_t core[4][3] = {
      {0, 221, 170}, {255, 51, 119}, {68, 170, 255}, {255, 102, 221}};
  static const uint8_t hi[4][3] = {
      {128, 255, 210}, {255, 160, 185}, {140, 240, 255}, {255, 180, 255}};
  static const uint8_t rim[4][3] = {
      {41, 255, 189}, {255, 123, 132}, {132, 148, 222}, {247, 148, 231}};

  for (int g = 0; g < 6; g++) {
    for (int k = 0; k < 4; k++) {
      for (int py0 = 0; py0 < 28; py0++) {
        for (int px0 = 0; px0 < 28; px0++) {
          float x = (float)px0 - 13.5f, y = (float)py0 - 13.5f;
          float r = sqrtf(x * x + y * y);
          float gd = glyph_dist(k, x, y);
          unsigned rr = 0, gg = 0, bb = 0, aa = 0;
          if (g == 3 || g == 5) {
            // ed02_icon_ar04, ar01, ar03, ar02, in X/A/B/Y order.
            static const int u[4] = {240, 192, 240, 192}, v[4] = {48, 0, 0, 48};
            uint32_t color =
                tex_get(&atl[EDIT_KEYS], u[k] + (px0 * 48 + 24) / 28,
                        v[k] + (py0 * 48 + 24) / 28);
            aa = color & 255;
            rr = color >> 24;
            gg = (color >> 16) & 255;
            bb = (color >> 8) & 255;
            if (g == 5) {
              rr = rr * 2 / 5;
              gg = gg * 2 / 5;
              bb = bb * 2 / 5;
            }
          } else if (g == 0 || g == 1) {
            /* Match the target silhouette to the incoming note. */
            if (r <= 11.6f) {
              aa = r > 10.6f ? (unsigned)((11.6f - r) * 255.f) : 255u;
              if (r >= 9.6f) {
                rr = 8;
                gg = 8;
                bb = 24;
              } else if (r >= 8.2f) {
                rr = g == 1 ? rim[k][0] : 245;
                gg = g == 1 ? rim[k][1] : 245;
                bb = g == 1 ? rim[k][2] : 255;
              } else {
                rr = 41;
                gg = 41;
                bb = 82;
              }
              if (gd < 1.9f) {
                rr = 16;
                gg = 16;
                bb = 38;
              }
              if (gd < 1.15f) {
                rr = 245;
                gg = 248;
                bb = 255;
              }
            }
          } else {
            /* Normal and silver hold notes. */
            float rad = 10.2f;
            if (r <= rad + 2.0f) {
              float t = (y + rad) / (2.f * rad);
              if (t < 0.f)
                t = 0.f;
              if (t > 1.f)
                t = 1.f;
              if (r > rad) {
                float sa = (1.f - (r - rad) * 0.5f);
                aa = (unsigned)(sa * 96.f);
                rr = 8;
                gg = 8;
                bb = 24;
              } else if (r >= rad - 1.5f) {
                aa = 255u;
                rr = g == 4 ? 42 : 16;
                gg = g == 4 ? 41 : 16;
                bb = g == 4 ? 82 : 36;
              } else {
                aa = 255u;
                if (g == 4) {
                  float sh = 1.f - t * 0.55f;
                  rr = (unsigned)(215 * sh);
                  gg = (unsigned)(215 * sh);
                  bb = (unsigned)(228 * sh);
                  if (r >= rad - 2.9f) {
                    rr = core[k][0];
                    gg = core[k][1];
                    bb = core[k][2];
                  }
                } else {
                  rr = (unsigned)(hi[k][0] * (1.f - t) + core[k][0] * t);
                  gg = (unsigned)(hi[k][1] * (1.f - t) + core[k][1] * t);
                  bb = (unsigned)(hi[k][2] * (1.f - t) + core[k][2] * t);
                  if (y < -2.f && r < rad - 2.8f) {
                    rr = (rr * 3u + 255u) / 4u;
                    gg = (gg * 3u + 255u) / 4u;
                    bb = (bb * 3u + 255u) / 4u;
                  }
                }
                if (gd < 2.2f) {
                  rr = 14;
                  gg = 14;
                  bb = 32;
                }
                if (gd < 1.35f) {
                  rr = 255;
                  gg = 255;
                  bb = 255;
                }
              }
            }
          }
          badge_px[g][k][py0 * 28 + px0] = pack_rgba(rr, gg, bb, aa);
        }
      }
    }
  }
  badges_ready = true;
}
static uint32_t classic_px[6][4][28 * 28];
// The PSP clock pivot is at (48,15). Cache antialiased rotations as
// sparse pixels so the Old 3DS does no texture resampling during play.
enum { CLOCK_PHASES=96, CLOCK_INK=288 };
typedef struct { int8_t x,y; uint8_t light,alpha; } ClockPixel;
static ClockPixel clock_px[CLOCK_PHASES][CLOCK_INK];
static unsigned clock_count[CLOCK_PHASES];
static void bake_clock(void) {
  memset(clock_count,0,sizeof clock_count);
  if (!pointer.pixels || pointer.w!=64 || pointer.h!=64) return;
  uint32_t key=tex_get(&pointer,63,63);
  for (int f=0;f<CLOCK_PHASES;f++) {
    float angle=f*(6.2831853f/CLOCK_PHASES);
    float cs=cosf(angle)*1.58f,sn=sinf(angle)*1.58f;
    for (int y=-19;y<=19;y++) for (int x=-19;x<=19;x++) {
      unsigned lit=0,n=0;
      for(int j=-1;j<=1;j+=2) for(int i=-1;i<=1;i+=2) {
        float dx=x+i*.25f,dy=y+j*.25f;
        int a=(int)(48+dx*cs-dy*sn), b=(int)(15.5f-dx*sn-dy*cs);
        if(a<39 || a>56 || b<6 || b>46) continue;
        uint32_t c=tex_get(&pointer,a,b);
        if(c==key) continue;
        lit+=c>>24;
        n++;
      }
      if(n && clock_count[f]<CLOCK_INK)
        clock_px[f][clock_count[f]++]=(ClockPixel){x,y,lit/n,n*255/4};
    }
  }
}
static void bake_classic(Cpk *data) {
  static const char *const names[6][4] = {
    {"sankaku_nagaoshi_t.png", "maru_nagaosh_t.png", "64p_batsu00.png", "shikaku_nagaoshi_t.png"},
    {"4t_002/sankaku_nagaoshi_t.png", "4t_002/maru_nagaosh_t.png", "btn_4t/tex/batsu_nagaoshi_t.png", "4t_002/shikaku_nagaoshi_t.png"},
    {"sankaku0226_b.png", "maru0226_b.png", "batu0226_b.png", "shikaku0226_b.png"},
    {"sankaku_up_04.png", "maru_right_04.png", "batsu_down_04.png", "shikaku_left_04.png"},
    {"sankaku_nagaosi0124_b.png", "maru_nagaosi0124_b.png", "batu_nagaosi0124_b.png", "sikaku_nagaosi0124_b.png"},
    {"btn_3t/tex/ue.png","btn_3t/tex/migi.png","btn_3t/tex/sita.png","btn_3t/tex/hidari.png"},
  };
  for (int g=0; g<6; ++g) for (int k=0; k<4; ++k) {
    Texture t={0};
    uint32_t *out=classic_px[g][k];
    memcpy(out,badge_px[g][k],sizeof classic_px[0][0]);
    if (igb_extract_tex(data,"target.igb",names[g][k],&t) && t.w==64 && t.h==64) {
      uint32_t key=g==5 ? tex_get(&t,k<2?63:0,k<2?0:63) : tex_get(&t,0,0);
      for(int j=0;j<28;j++) for(int i=0;i<28;i++) {
        float x=i-13.5f,y=j-13.5f;
        if(g==5) {
          // Each PSP direction occupies a different mirrored half of its atlas.
          // Resample into a 24px target and keep the original direction color.
          unsigned r=0,green=0,blue=0,n=0;
          for(int v=-1;v<=1;v++) for(int u=-1;u<=1;u++) {
            float sx=x*2.67f+u, sy=y*2.67f+v;
            int a=k==0 ? 32+(int)fabsf(sx) : k==2 ? 31-(int)fabsf(sx) : (int)floorf(32+sx);
            int b=k==1 ? 31-(int)fabsf(sy) : k==3 ? 32+(int)fabsf(sy) : (int)floorf(32-sy);
            if((unsigned)a>=64 || (unsigned)b>=64) continue;
            uint32_t c=tex_get(&t,a,b);
            // The blue atlas dithers the background over multiple palette entries.
            if (c==key || (k==2 && (c>>24)<80 && ((c>>16)&255)>170 && ((c>>8)&255)>230)) continue;
            r+=c>>24; green+=(c>>16)&255; blue+=(c>>8)&255; n++;
          }
          out[j*28+i]=n ? pack_rgba(r/n,green/n,blue/n,n*255/9) : 0;
        } else if(g<2) {
          // The left half holds a mirrored target. The cross is stored upright as +.
          if(k==2) {
            float u=(x-y)*.707107f;
            y=(x+y)*.707107f;
            x=u;
          }
          float scale = g==0 ? 3.18f : 2.65f;
          // Average only foreground texels, retaining fractional edge coverage.
          unsigned r=0,green=0,blue=0,n=0;
          for(int v=-1;v<=1;v++) for(int u=-1;u<=1;u++) {
            int a=31-(int)(fabsf(x*scale+u)), b=(int)(32+y*scale+v);
            if(a<0 || (unsigned)b>=64) continue;
            uint32_t c=tex_get(&t,a,b);
            if(c==key) continue;
            r+=c>>24;
            green+=(c>>16)&255;
            blue+=(c>>8)&255;
            n++;
          }
          out[j*28+i]=n ? pack_rgba(r/n,green/n,blue/n,n*255/9) : 0;
        } else {
          // The flying symbols occupy the middle of a vertically flipped cell.
          int a=(int)(32.5f+x*1.25f), b=(int)((g==4?32.f:30.f)-y*1.25f);
          out[j*28+i]=tex_get(&t,a,b);
        }
      }
    }
    tex_free(&t);
  }
}
static void editor_sprite(uint16_t *dst,int width,int x,int y,int kind,bool classic) {
  if (!badges_ready) return;
  int group=kind>=8 ? 4 : kind>=4 ? 3 : 2;
  const uint32_t *src=classic ? classic_px[group][kind&3] : badge_px[group==3?2:group][kind&3];
  for(int j=0;j<20;j++) for(int i=0;i<20;i++) {
    uint32_t c=src[((j*28+14)/20)*28+(i*28+14)/20];
    if ((c&255)<100) continue;
    int sx=x+i-10,sy=y+j-10;
    if ((unsigned)sx>=(unsigned)width || (unsigned)sy>=240) continue;
    int idx=sx*240+239-sy;
    dst[idx]=(uint16_t)(((c>>27)<<11)|(((c>>18)&63)<<5)|((c>>11)&31));
    if(width==400 && ui_alpha_mode)ui_alpha[idx]=255;
  }
}
void art_editor_symbol(uint16_t *dst,int x,int y,int kind) {
  editor_sprite(dst,320,x,y,kind,true);
}
static void editor_key(int x,int y,int kind,bool classic) {
  editor_sprite(screen,400,x,y,kind,classic);
  if(!classic && kind>=4 && kind<8) label_screen(x+6,y-10,"W",0,400,0xffe0);
}
void art_note_target(uint16_t *dst, int x, int y, int k, int kind, bool classic) {
  if (!badges_ready)
    return;
  // The original target.igb arrow is already drawn by art_target_fx.
  if (kind >= 4 && kind < 8 && (classic || (tgt_arrow.pixels && tgt_arrow.w == 64 &&
      tgt_arrow.h == 64)))
    return;
  int grp = kind >= 8 ? 1 : kind >= 4 ? 5 : 0;
  const uint32_t *src = classic && grp < 2 ? classic_px[grp][k & 3] : badge_px[grp][k & 3];
  for (int j = 0; j < 28; j++)
    for (int i = 0; i < 28; i++) {
      uint32_t p = src[j * 28 + i];
      unsigned a = p & 255u;
      if (a)
        blend_ov_rgba(dst, x - 14 + i, y - 14 + j, p >> 24, (p >> 16) & 255u,
                      (p >> 8) & 255u, a);
    }
}
void art_note_fly(uint16_t *dst, int x, int y, int kind, bool classic) {
  if (!badges_ready)
    return;
  int grp = kind >= 8 ? 4 : (kind >= 4 ? 3 : 2);
  const uint32_t *src = classic ? classic_px[grp][kind & 3] : badge_px[grp][kind & 3];
  for (int j = 0; j < 28; j++)
    for (int i = 0; i < 28; i++) {
      uint32_t p = src[j * 28 + i];
      unsigned a = p & 255u;
      if (a)
        blend_ov_rgba(dst, x - 14 + i, y - 14 + j, p >> 24, (p >> 16) & 255u,
                      (p >> 8) & 255u, a);
    }
}
static void note_pos_sc(Note n, float u, float sn, float cs, int *ox, int *oy) {
  float along = n.distance * .001f * u;
  float side = n.amplitude * .05f * sinf(3.14159265f * n.cycles * u);
  *ox = n.x + lroundf((sn * along + cs * side) * (400.f / 480));
  *oy = n.y + lroundf((-cs * along + sn * side) * (240.f / 272));
}
void art_hold_ribbon(uint16_t *dst, Note n, float u_from, float u_to, int k,
                     unsigned scroll_px) {
  const Texture *tex = &line_btn[k & 3];
  if (!tex->pixels || u_to <= u_from)
    return;
  float angle = n.angle * 0.017453293f;
  float sn = sinf(angle), cs = cosf(angle);
  int sx0, sy0, sx1, sy1;
  note_pos_sc(n, u_from, sn, cs, &sx0, &sy0);
  note_pos_sc(n, u_to, sn, cs, &sx1, &sy1);
  float tdx = (float)(sx1 - sx0), tdy = (float)(sy1 - sy0);
  float span = sqrtf(tdx * tdx + tdy * tdy);
  if (span < 1.0f)
    return;
  int steps = (int)(span * 0.25f) + 1;
  if (steps < 1)
    steps = 1;
  if (steps > 20)
    steps = 20;
  int hw = 6;
  float last_nx = -tdy / span, last_ny = tdx / span;
  for (int i = 0; i < steps; i++) {
    float s0 = u_from + (u_to - u_from) * (float)i / (float)steps;
    float s1 = u_from + (u_to - u_from) * (float)(i + 1) / (float)steps;
    int x0, y0, x1, y1;
    note_pos_sc(n, s0, sn, cs, &x0, &y0);
    note_pos_sc(n, s1, sn, cs, &x1, &y1);
    float dx = (float)(x1 - x0), dy = (float)(y1 - y0);
    float len = sqrtf(dx * dx + dy * dy);
    float nx = last_nx, ny = last_ny;
    if (len >= 0.5f) {
      nx = -dy / len;
      ny = dx / len;
      last_nx = nx;
      last_ny = ny;
    } else if (steps > 1) {
      continue;
    }
    unsigned tx = (unsigned)((int)(s0 * 96.f) + (int)scroll_px) & 127u;
    int ilen = (int)len + 1;
    if (ilen > 400)
      ilen = 400;
    for (int l = 0; l <= ilen; l++) {
      float f = (float)l / (float)(ilen > 0 ? ilen : 1);
      float cx = (float)x0 + dx * f, cy = (float)y0 + dy * f;
      for (int w = -hw; w <= hw; w++) {
        int xx = lroundf(cx + nx * (float)w), yy = lroundf(cy + ny * (float)w);
        unsigned ty = 33u + (unsigned)((w + hw) * 29 / (2 * hw));
        uint32_t p = tex_get(tex, tx, ty);
        unsigned a = div255((p & 255u) * 220u);
        if (a >= 12u)
          blend_ov_rgba(dst, xx, yy, p >> 24, (p >> 16) & 255u, (p >> 8) & 255u,
                        a);
      }
    }
  }
}
static void bake_hit_masks(void);
bool art_init(const char *root) {
  bake_hit_masks();
  init_blend_lut();
  Texture base = {0};
  if (!open_archive(&data, root, 3))
    return false;
  for (int i = 0; i < 9; i++)
    lazy_entries[i] = cpk_find(&data, lazy_names[i]);
  if (!front_load() || !load(thumbs, "rtmg_thum_01.png", 512, 512) ||
      !load(thumbs + 1, "rtmg_thum_02.png", 256, 256) ||
      !load(&sprite, "pv_sprite01.png", 512, 256) ||
      !load(&base, "mtit_base_01.png", 512, 512)) {
    art_close();
    return false;
  }
  static const char *const layers[]={"hom_e01_font","hom_e01_ring",
                                    "hom_e01_shine_03","hom_e02window"};
  igb_sweep(&data,sweep);
  for (int i=0;i<4;i++) {
    Texture *t=&arrival[i];
    if (!igb_extract_tex(&data,"effect_mode.igb",layers[i],t)) continue;
    // Black represents zero light in the two additive PSP textures.
    if (i<2) for (unsigned j=0;j<t->pw*t->ph;j++) {
      unsigned a=(t->pixels[j]>>8)&255;
      t->pixels[j]=0x38eaff00u|a;
    }
  }
  load(&load_base, "load_base_01.png", 32, 32);
  for (int i = 0; i < 4; i++) {
    char ln[24];
    snprintf(ln, sizeof ln, "line%02d.png", i + 2);
    load(&line_btn[i], ln, 128, 64);
  }
  bake_badges();
  bake_classic(&data);
  igb_extract_tex(&data, "target.igb", "btn_0/tex/sankaku_nagaoshi_t.png",
                  &pointer);
  bake_clock();
  igb_extract_tex(&data, "target.igb", "effect.png", &tgt_glow);
  igb_extract_tex(&data, "target.igb", "effect2.png", &tgt_ring);
  igb_extract_tex(&data, "target.igb", "btn_3t/tex/ue.png", &tgt_arrow);
  blit(background, 240, 0, 0, 400, 240, &base, 0, 0, 480, 272);
  tex_free(&base);
  // Store straight RGB plus the original PSP coverage, including the warning overlay.
  bool prev_alpha=ui_alpha_mode;
  ui_alpha_mode=true;
  memset(ui_alpha,0,sizeof ui_alpha);
  for (int warn = 0; warn < 2; warn++) {
    screen = borders[warn];
    // The danger strips contain only red accents. Their transparent
    // centers must preserve the normal score and lyric backplates.
    if (!warn) {
      memset(screen, 0, sizeof borders[0]);
      part(HUD, 0, 309, 480, 24, 0, 0);
      part(HUD, 0, 333, 480, 60, 0, 212);
    } else {
      memcpy(screen, borders[0], sizeof borders[0]);
      part(HUD, 0, 398, 480, 24, 0, 0);
      part(HUD, 0, 422, 480, 60, 0, 212);
    }
    if (!warn) tile(&sprite, 494, 0, 11, 11, 5, 3);
    for(int x=0;x<400;x++){
      memcpy(border_alpha[warn][x],ui_alpha+x*240,56);
      memcpy(border_alpha[warn][x]+56,ui_alpha+x*240+216,24);
    }
  }
  ui_alpha_mode=prev_alpha;
  memset(ui_alpha,0,sizeof ui_alpha);
  return true;
}
bool art_select_edit(int pv, bool use_edit_bg) {
  if (!use_edit_bg)
    return art_select(pv);
  if (selected == -99 && pv_start_tex.pixels)
    return true;
  Texture t = {0};
  tex_free(&pv_start_tex);
  selected = -1;
  if (!load(&t, "pv_start_edit.png", 512, 512))
    return art_select(pv);
  for (int i = 0; i < 240 * 44; i++)
    title[i] = 0x1085;
  blit(title, 44, 0, 0, 240, 44, &t, 0, 272, 480, 88);
  pv_start_tex = t;
  selected = -99;
  return true;
}
bool art_select(int pv) {
  if (selected == pv && pv_start_tex.pixels)
    return true;
  Texture t = {0};
  char name[32];
  snprintf(name, sizeof name, "pv_start_%02d.png", pv);
  tex_free(&pv_start_tex);
  selected = -1;
  if (!load(&t, name, 512, 512))
    return false;
  for (int i = 0; i < 240 * 44; i++)
    title[i] = 0x1085;
  blit(title, 44, 0, 0, 240, 44, &t, 0, 272, 480, 88);
  pv_start_tex = t;
  selected = pv;
  return true;
}
static char lyrics[100][52];
void art_lyric_top(uint16_t *dst, unsigned id) {
  if (!id || id >= 100 || !lyrics[id][0])
    return;
  screen = dst;
  /* PSP bottom lyric bar: shadow (83,254), text (82,253) */
  label(83, 254, lyrics[id], 398, 0x2104);
  label(82, 253, lyrics[id], 398, 65535);
}
void art_lyric(uint16_t *dst, unsigned id) {
  if (!id || id >= 100 || !lyrics[id][0])
    return;
  int w = (int)strlen(lyrics[id]) * 6;
  screen = dst;
  box(0, 239, 384, 18, 0x1085);
  label((320 - w) * 3 / 5, 241, lyrics[id], 384, 65535);
}
bool art_prepare(int pv) {
  memset(lyrics, 0, sizeof lyrics);
#ifdef __3DS__
  FILE *ly = fopen("sdmc:/diva3ds/lyrics.bin", "rb");
#else
  FILE *ly = fopen("build/lyrics.bin", "rb");
#endif
  if (ly) {
    if (pv >= 0 && pv < 100 && !fseek(ly, pv * (long)sizeof lyrics, SEEK_SET) &&
        fread(lyrics, 1, sizeof lyrics, ly) == sizeof lyrics) {
      for (int i = 0; i < 100; i++)
        lyrics[i][51] = 0;
    } else
      memset(lyrics, 0, sizeof lyrics);
    fclose(ly);
  }
  Texture t = {0};
  char name[32];
  snprintf(name, sizeof name, "load_%02u.png", (unsigned)pv % 32u);
  if (!load(&t, name, 512, 512))
    return false;
  blit(loading, 240, 0, 0, 400, 240, &t, 16, 120, 480, 272);
  tex_free(&t);
  return true;
}
void art_play(uint16_t *fb) { memcpy(fb, background, sizeof background); }
void art_loading(uint16_t *fb) { memcpy(fb, loading, sizeof loading); }
bool art_boot(uint16_t *dst, const char *root, int step, int alpha255) {
  static const char *const names[4] = {"wng_01.png", "logo_SEGA.png",
                                       "logo_Crypton.png", "logo_dingo.png"};
  if (step < 0 || step >= 4) {
    boot_cached = -1;
    return false;
  }
  if (boot_cached != step) {
    Texture t = {0};
    bool ok = false;
    if (step == 0) {
      Cpk *c = calloc(1, sizeof *c);
      if (c && open_archive(c, root, 0)) {
        ok = tex_open(&t, c, names[0]);
        cpk_close(c);
      }
      free(c);
    } else {
      ok = tex_open(&t, &data, names[step]);
    }
    if (!ok || t.w < 496u || t.h < 392u) {
      tex_free(&t);
      return false;
    }
    for (unsigned i = 0; i < 400 * 240; i++)
      boot_img[i] = 0xffffu;
    blit(boot_img, 240, 0, 0, 400, 240, &t, 16, 120, 480, 272);
    tex_free(&t);
    boot_cached = step;
  }
  if (alpha255 <= 0) {
    for (unsigned i = 0; i < 400 * 240; i++)
      dst[i] = 0xffffu;
  } else if (alpha255 >= 255) {
    memcpy(dst, boot_img, sizeof boot_img);
  } else {
    unsigned a = (unsigned)alpha255, inv = 255u - a;
    for (unsigned i = 0; i < 400 * 240; i++) {
      unsigned p = boot_img[i];
      unsigned r = div255((p >> 11) * a + 31u * inv);
      unsigned g = div255(((p >> 5) & 63u) * a + 63u * inv);
      unsigned b = div255((p & 31u) * a + 31u * inv);
      dst[i] = (uint16_t)((r << 11) | (g << 5) | b);
    }
  }
  return true;
}
void art_grade_at(uint16_t *fb, unsigned grade, int y) {
  if (grade > 4)
    return;
  if (y < 0)
    y = 0;
  if (y > 240 - 18)
    y = 240 - 18;
  blit(fb, 240, 171, y, 58, 18, &sprite, grade * 58, 114, 58, 18);
}
void art_grade(uint16_t *fb, unsigned grade) { art_grade_at(fb, grade, 214); }
void art_load_icon(uint16_t *fb, int x, int y, int frame) {
  if (!load_base.pixels)
    return;
  int f = frame & 3;
  blit(fb, 240, x, y, 10, 10, &load_base, (f & 1) * 10, (f >> 1) * 10, 10, 10);
}
void art_target_fx(uint16_t *fb, int x, int y, int kind, float u, bool classic) {
  if (classic && kind>=4 && kind<8 && badges_ready) {
    const uint32_t *src=classic_px[5][kind&3];
    for(int j=0;j<28;j++) for(int i=0;i<28;i++) {
      uint32_t c=src[j*28+i];
      if(c&255) blend_ov_rgba(fb,x+i-14,y+j-14,c>>24,(c>>16)&255,(c>>8)&255,c&255);
    }
  } else if (kind >= 4 && kind < 8) {
    // ue.png stores a mirrored half-arrow in the right half of the atlas.
    const Texture *ar = &tgt_arrow;
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    int k = kind & 3;
    uint32_t bg_key = (ar->pixels && ar->w == 64 && ar->h == 64)
                          ? tex_get(ar, 63, 63)
                          : 0u;
    for (int a = -13; a <= 13 && ar->pixels && ar->w == 64 && ar->h == 64; a++)
      for (int b = -12; b <= 12; b++) {
        int xx = x + a * dx[k] + b * dy[k], yy = y + a * dy[k] - b * dx[k];
        if ((unsigned)xx >= 400 || (unsigned)yy >= 240)
          continue;
        uint32_t p = tex_get(ar, 32 + abs(b) * 5 / 2, (a + 13) * 2);
        if (p == bg_key)
          continue;
        fb[xx * 240 + 239 - yy] = (p >> 24) > 180 ? 65535 : 0x1085;
        hit_alpha[xx * 240 + 239 - yy] = 255;
      }
  }
  if (classic && clock_count[0]) {
    unsigned f=(unsigned)lroundf(u*CLOCK_PHASES)%CLOCK_PHASES;
    for(unsigned i=0;i<clock_count[f];i++) {
      ClockPixel p=clock_px[f][i];
      unsigned v=p.light;
      blend_ov_rgba(fb,x+p.x,y+p.y,v,v,v<239?v+16:255,p.alpha);
    }
    return;
  }
  // Inverse sample the small clock hand from the original 64x64 atlas.
  int cs = lroundf(cosf(u * 6.2831853f) * 256),
      sn = lroundf(sinf(u * 6.2831853f) * 256);
  if (!pointer.pixels || pointer.w != 64 || pointer.h != 64)
    return;
  for (int i = -17; i <= 17; i++)
    for (int j = -17; j <= 17; j++) {
      if ((unsigned)(x + i) >= 400 || (unsigned)(y + j) >= 240)
        continue;
      int a = 48 + ((i * cs - j * sn) * 2 >> 8),
          b = 15 - ((i * sn + j * cs) * 2 >> 8);
      if (a < 39 || a > 56 || b < 6 || b > 46)
        continue;
      uint32_t p = tex_get(&pointer, a, b);
      unsigned r = p >> 24;
      if ((p & 255) > 32 && (r < 70 || r > 180)) {
        fb[(x + i) * 240 + 239 - y - j] = r > 180 ? 65535 : 0x1085;
        hit_alpha[(x + i) * 240 + 239 - y - j] = 255;
      }
    }
}

void art_menu_card(uint16_t *dst, int sel, bool english) {
  if ((unsigned)sel >= 37) return;
  const char *name = english ? songs_en[sel] : songs[sel];
  if (sel == 36 && english) name = "Ievan Polkka";
  bool was_alpha = ui_alpha_mode;
  uint16_t *prev = screen;
  ui_alpha_mode = false;
  screen = dst;
  const unsigned char *p = (const unsigned char *)name;
  for (int row = 0; *p && row < 2; row++) {
    const unsigned char *start = p, *space = NULL;
    int width = 0;
    while (*p) {
      const unsigned char *q = p;
      unsigned code = next_char(&q);
      width += code > 255 ? 12 : 6;
      if (width > 228) break;
      if (code == ' ') space = p;
      p = q;
    }
    if (*p && space && space > start) p = space;
    char line[160] = {0};
    if (p-start >= (int)sizeof line) break;
    memcpy(line, start, (size_t)(p-start));
    while (*p == ' ') ++p;
    label_screen(160-label_px_width(line)/2,row ? 60 : *p ? 44 : 52,line,40,280,65535);
  }
  screen = prev;
  ui_alpha_mode = was_alpha;
}
void art_card(uint16_t *dst) {
  for (int i = 0; i < 240; i++)
    memcpy(dst + (i + 40) * 240 + 240 - 80, title + i * 44, 88);
}
static void digits_p(unsigned value, int count, int x, int y, int id, int u,
                     int v, int w, int h, int pitch) {
  while (count--) {
    int d = (value % 10 + 9) % 10;
    part(id, u + d * w, v, w, h, x + pitch * count, y);
    value /= 10;
    if (!value && id == RES)
      break;
  }
}
uint8_t hit_alpha[400 * 240];
void art_hud_t(uint16_t *dst, const Game *g, int t_us) {
  memset(hit_alpha, 0, sizeof hit_alpha);
  screen = dst;
  bool warn = g->life < 64u;
  ov_alpha_active=transparent_play;
  if (transparent_play) {
    memcpy(dst, borders[warn], sizeof borders[warn]);
    for(int x=0;x<400;x++){
      memcpy(hit_alpha+x*240,border_alpha[warn][x],56);
      memcpy(hit_alpha+x*240+216,border_alpha[warn][x]+56,24);
    }
  } else {
    art_play(dst);
    for (int x=0;x<400;x++) for(int j=0;j<80;j++) {
      unsigned a=border_alpha[warn][x][j];
      if (!a) continue;
      int iy=j<56 ? j : j+160;
      unsigned rgb=borders[warn][x*240+iy];
      blend_ov_rgba(dst,x,239-iy,(rgb>>11)*255/31,((rgb>>5)&63)*255/63,
                    (rgb&31)*255/31,a);
    }
  }
  if (g->sel >= 0 && g->sel < 37) {
    const char *stitle = g->save.lang ? songs_en[g->sel] : songs[g->sel];
    label(22, 3, stitle, 270, 0x2104);
    label(21, 2, stitle, 270, 65535);
  }
  tile(&sprite, 266, 80 - 14 * (g->diff & 3), 78, 14, 277, 1);
  /* PSP score digits: 7x 18x18, pitch 13.5px (371..466, y=0) */
  {
    unsigned sc = g->score;
    for (int i = 6; i >= 0; i--) {
      int d = (int)((sc % 10u + 9u) % 10u);
      int sx = 371 + (i * 27) / 2;
      part(HUD, d * 18, 21, 18, 18, sx, 0);
      sc /= 10u;
    }
  }
  /* Japanese lyrics in top-screen bottom black bar (PSP exact) */
  art_lyric_top(dst, g->pv_state.lyric);
  /* Chance Time masks, corner icon, start/end banners & bonus popup */
  if (g->pv_state.chance) {
    part(HUD, 198, 0, 81, 22, 0, 250);
  }
  if (g->chance_start_us >= 0 && t_us >= g->chance_start_us &&
      t_us - g->chance_start_us < 2500000) {
    part(HUD, 0, 104, 368, 23, 56, 226);
  }
  if (g->chance_end_us >= 0 && t_us >= g->chance_end_us &&
      t_us - g->chance_end_us < 2500000) {
    part(HUD, 0, 128, 368, 23, 56, 226);
    if (g->chance_end_bonus > 0) {
      char cb[12];
      int n = snprintf(cb, sizeof cb, "%u", g->chance_end_bonus);
      int x0 = 240 - (n * 12) / 2;
      for (int i = 0; i < n; i++) {
        int d = cb[i] - '0';
        int col = (d + 9) % 10;
        part(HUD, col * 13, 41, 13, 14, x0 + i * 12, 208);
      }
    }
  }
  /* Life gauge at PSP (13, 228) */
  unsigned step = g->life / 16u;
  if (step == 0u) {
    tile(&sprite, 228, 76, 38, 38, 13, 228); /* ! danger */
  } else if (step <= 3u) {
    tile(&sprite, 152 + (int)(step - 1u) * 38, 38, 38, 38, 13, 228);
    tile(&sprite, 228, 76, 38, 38, 13, 228);
  } else if (step <= 14u) {
    unsigned idx = step - 1u;
    tile(&sprite, (int)(idx % 13u) * 38, (int)(idx / 13u) * 38, 38, 38, 13,
         228);
  } else {
    tile(&sprite, 38, 38, 38, 38, 13, 228);
    if (((t_us / 200000) & 1) == 0)
      tile(&sprite, 76, 38, 38, 38, 13, 228);
    tile(&sprite, 190, 76, 38, 38, 13, 228); /* MAX note icon */
  }
  ov_alpha_active=0;
}
void art_hud(uint16_t *dst, const Game *g) { art_hud_t(dst, g, 0); }
void art_pause(uint16_t *dst, const Game *g) {
  static const char *const items[3] = {"RESUME", "RETRY", "RETURN"};
  screen = dst;
  /* Clear hit_alpha behind opaque pause popup & help bar so HUD holes never
   * appear */
  for (int i = px(132); i < px(348) && i < 400; i++)
    for (int j = py(82); j < py(190) && j < 240; j++)
      hit_alpha[240 * i + 239 - j] = 0;
  for (int i = 0; i < 400; i++)
    for (int j = py(254); j < 240; j++)
      hit_alpha[240 * i + 239 - j] = 0;
  box(0, 254, 480, 18, 0x0841);
  popup(132, 82);
  for (int i = 0; i < 3; i++) {
    int y = 96 + i * 20;
    if (g->pause_sel == i) {
      part(BAR, 136, 142, 52, 18, 160, y - 3);
      for (int k = 0; k < 3; k++)
        part(BAR, 188, 142, 16, 18, 212 + k * 16, y - 3);
      part(BAR, 204, 142, 52, 18, 260, y - 3);
    }
    label(208, y, items[i], 320, g->pause_sel == i ? 65535 : 0x9cd3);
  }
  char tmp[32];
  snprintf(tmp, sizeof tmp, "OFFSET %+d ms", (int)g->save.audio_offset_ms);
  label(182, 158, tmp, 326, g->save.audio_offset_ms ? 0xffe0 : 0x5fdf);
  part(HELP, 32, 110, 480, 18, 0, 254);
  label(248, 255, "A OK   B RESUME", 477, 65535);
}
void art_result(uint16_t *dst, const Game *g) {
  screen = dst;
  unsigned p1 = g->result_phase1_ms ? g->result_phase1_ms : 3000u;
  unsigned t_flash = 750u + p1;
  unsigned t_banner = t_flash + 500u;
  unsigned t_win = t_banner + 1500u;
  unsigned t_count_end = t_win + 1300u;
  unsigned t_stamp = t_count_end + 500u;
  unsigned t_btn = t_stamp + 500u;
  /* Phase 1: animation-only, completely unobstructed 3D scene */
  if (g->result_ms < t_banner)
    return;
  /* Banner phase: menu_result.txt names are SWAPPED vs actual pixels! */
  /* v=228 is actual "NOT CLEAR..." (pink), v=278 is actual "CLEAR!!!" (yellow)
   */
  if (g->result_ms < t_win) {
    part(RES, 0, g->failed ? 228 : 278, 480, 50, 0, g->failed ? 197 : 111);
    return;
  }
  bool count_done = g->result_skip || g->result_ms >= t_count_end;
  bool show_stamp = g->result_skip || g->result_ms >= t_stamp;
  bool show_btns = g->result_skip || g->result_ms >= t_btn;
  unsigned rank = g->failed ? 0u : (g->result_rank <= 5u ? g->result_rank : 0u),
           rate = clear_rate_x100(g);
  static const int u[] = {212, 212, 212, 0, 0, 0},
                   v0[] = {144, 96, 48, 144, 96, 48},
                   v1[] = {168, 120, 72, 168, 120, 72};
  part(RES, 0, 0, 480, 22, 0, 0);
  if (g->sel >= 0 && g->sel < 37)
    label(252, 2, g->save.lang ? songs_en[g->sel] : songs[g->sel], 477, 65535);
  float f = count_done ? 1.0f : (float)(g->result_ms - t_win) / 1300.0f;
  if (f < 0.0f)
    f = 0.0f;
  if (f > 1.0f)
    f = 1.0f;
  if (!transparent_play)
    part(WIN, 0, 0, 480, 254, 0, 0);
  if (show_stamp) {
    part(RES, u[rank], v0[rank], 212, 24, 134, 40);
    part(RES, u[rank], v1[rank], 212, 24, 134, 40);
    if (g->new_record && !g->failed)
      part(RES, 344, 192, 40, 18, 324, 151); /* orange "HI SCORE!" */
  }
  part(RES, 258 - 86 * (g->diff & 3), 192, 86, 18, 119, 71);
  part(RES, 0, 210, 144, 18, 219, 71);
  int stars = (int)song_stars(g->sel, g->diff);
  if (stars > 10)
    stars = 10;
  for (int i = 0; i < stars; i++)
    part(RES, 144, 210, 18, 18, 219 + i * 14, 71);
  /* Left column: rslt_numb_sm (162,210,10,10), pitch 9, units x=189 */
  digits_p(g->chart.count, 4, 162, 100, RES, 162, 210, 10, 10, 9);
  unsigned disp_rate = count_done ? rate : (unsigned)(rate * f);
  /* CLEAR RATING (%): inside "(   %)" gap x=[129..146] */
  digits_p(disp_rate / 100u, 3, 129, 118, RES, 424, 168, 6, 10, 6);
  unsigned cf = g->grades[0] + g->grades[1];
  digits_p(count_done ? cf : (unsigned)(cf * f), 4, 162, 118, RES, 162, 210, 10,
           10, 9);
  digits_p(count_done ? g->best : (unsigned)(g->best * f), 4, 162, 136, RES,
           162, 210, 10, 10, 9);
  for (int i = 0; i < 5; i++)
    digits_p(count_done ? g->grades[i] : (unsigned)(g->grades[i] * f), 4, 162,
             154 + i * 18, RES, 162, 210, 10, 10, 9);
  /* Right column: score rows use sm (pitch 9, x0=379); DP rows use lg (pitch
   * 11, x0=367) */
  unsigned extra = g->combo_bonus + g->chance_score;
  unsigned stage_s = g->score > extra ? g->score - extra : 0;
  unsigned total_s = g->score;
  unsigned tot_dp = (unsigned)g->save.total_dp > 9999999u
                        ? 9999999u
                        : (unsigned)g->save.total_dp;
  digits_p(count_done ? stage_s : (unsigned)(stage_s * f), 7, 379, 100, RES,
           162, 210, 10, 10, 9);
  digits_p(count_done ? g->combo_bonus : (unsigned)(g->combo_bonus * f), 7, 379,
           118, RES, 162, 210, 10, 10, 9);
  digits_p(count_done ? g->chance_score : (unsigned)(g->chance_score * f), 7,
           379, 136, RES, 162, 210, 10, 10, 9);
  digits_p(count_done ? total_s : (unsigned)(total_s * f), 7, 379, 154, RES,
           162, 210, 10, 10, 9);
  digits_p(count_done ? g->earned_dp : (unsigned)(g->earned_dp * f), 7, 367,
           176, RES, 262, 210, 10, 12, 11);
  digits_p(count_done ? tot_dp : (unsigned)(tot_dp * f), 7, 367, 196, RES, 262,
           210, 10, 12, 11);
  if (show_btns) {
    int nbtn = g->failed ? 3 : 2;
    for (int i = 0; i < nbtn; i++) {
      int bx = (g->failed ? 290 : 342) + i * 52;
      int lv = g->failed ? (i == 0   ? 144
                            : i == 1 ? 96
                                     : 120)
                         : (i == 0 ? 96 : 120);
      bool act = (i == g->result_sel);
      // The neutral labels are baked into result_win_nm.png.
      if (act) {
        part(RES, 424, 48, 56, 24, bx, 216);
        part(RES, 424, lv, 56, 24, bx, 216);
      }
    }
    if (g->help_open) {
      popup_sized(116, 82, 8, 1);
      label(144, 108, "HELP ITEM", 356, 65535);
      label(144, 138, "NO HELP ITEMS", 356, 0x5fdf);
    }
    part(HELP, 32, 110, 480, 18, 0, 254);
    label(242, 255, g->help_open ? "A/B CLOSE" : "LEFT/RIGHT   A OK   B RETURN",
          477, 65535);
  }
}

void art_judge(uint16_t *dst, unsigned grade, int x, int y) {
  art_judge_combo(dst, grade, 0, x, y);
}
void art_judge_combo(uint16_t *dst, unsigned grade, unsigned combo, int x,
                     int y) {
  if (grade > 4)
    return;
  static const uint8_t ink_l[5] = {16, 21, 16, 24, 2};
  static const uint8_t ink_w[5] = {41, 35, 41, 33, 55};
  int jw = (ink_w[grade] * 5 + 3) / 6;
  int jh = 15;
  bool show_combo = (grade < 2 && combo >= 2u);
  char cb[8];
  int clen = 0, cw = 0;
  if (show_combo) {
    clen = snprintf(cb, sizeof cb, "%u", combo > 9999u ? 9999u : combo);
    for (int i = 0; i < clen; i++)
      cw += (cb[i] == '1') ? 7 : 10;
  }
  int total_w = jw + (show_combo ? (1 + cw) : 0);
  int left = x - total_w / 2;
  if (left < 4)
    left = 4;
  if (left + total_w > 396)
    left = 396 - total_w;
  // Keep judgments clear of the score, lyric strip and life gauge.
  int bottom = left < 56 ? py(212) : py(247);
  if (y < py(24)) y = py(24);
  if (y > bottom - jh) y = bottom - jh;
  ov_alpha_active = transparent_play ? 1 : 0;
  blit(dst, 240, left, y, jw, jh, &sprite, (int)grade * 58 + ink_l[grade], 114,
       ink_w[grade], 18);
  if (show_combo) {
    int dx = left + jw + 1;
    for (int i = 0; i < clen; i++) {
      int d = cb[i] - '0';
      int col = (d + 9) % 10;
      int dw = (d == 1) ? 7 : 10;
      blit(dst, 240, dx, y, dw, jh, &atl[HUD], col * 12 + (d == 1 ? 2 : 0), 0,
           (d == 1) ? 8 : 12, 18);
      dx += dw;
    }
  }
  ov_alpha_active = 0;
}
void art_judge_timed(uint16_t *dst, unsigned grade, unsigned combo,
                     int x, int y, int dt) {
  if (dt<0 || dt>=650000) return;
  judge_alpha=dt<=520000 ? 255u : (unsigned)(650000-dt)*255u/130000u;
  art_judge_combo(dst,grade,combo,x+7,y<43 ? y+14 : y-22);
  judge_alpha=255;
}

// Normalized masks sampled at a size determined by elapsed audio time.
// Baking once avoids sqrt, trigonometry and allocations in the draw loop.
enum { FX_SIDE=112 };
static uint32_t bubble[FX_SIDE][FX_SIDE];
static uint8_t flash[FX_SIDE][FX_SIDE];
static void bake_hit_masks(void) {
  for(int i=0;i<FX_SIDE;i++) for(int j=0;j<FX_SIDE;j++){
    float x=(i+.5f)/56-1, y=(j+.5f)/56-1;
    float d=sqrtf(x*x+y*y);
    if(d>=1) continue;
    float edge=fmaxf(0,(d-.89f)*10);
    float spec=fmaxf(0,1-4*((x+.33f)*(x+.33f)+(y+.48f)*(y+.48f)));
    unsigned a=(unsigned)((107+edge*80+spec*55)*fminf(1,(1-d)*36));
    unsigned r=65+edge*70+spec*50, g=36+edge*180+spec*138;
    // Eighth note inside the sphere, in the same position as the reference.
    float u=x-.10f, v=y+.71f;
    float head=(x+.13f)*(x+.13f)*10+(y-.40f+.31f*(x+.13f))*(y-.40f+.31f*(x+.13f))*21;
    float tail=(u-.04f)*(u-.04f)*6+(v-.40f)*(v-.40f)*7;
    bool note=head<1 || (fabsf(u)<.046f && v>=0 && v<1.1f) ||
              (u>0 && v>u*.53f && v<.81f && tail<1 && (tail>.55f || v<.38f));
    bubble[i][j]=note ? pack_rgba(51,239,191,164) : pack_rgba(r,g,255,a);
    float ray=fmaxf(0,1-fminf(fabsf(x),fabsf(y))/(.018f+.16f*(1-d)));
    float power=fmaxf(0,1-d*2.6f)+ray*ray*(1-d)*1.7f;
    flash[i][j]=(uint8_t)(255*fminf(1,power));
  }
}
void art_target_intro(uint16_t *dst,int x,int y,int dt) {
  if (dt<0 || dt>=240000 || tgt_ring.w!=64 || tgt_ring.h!=64 || !tgt_ring.pixels) return;
  int r=11+dt/13500;
  unsigned fade=(240000-dt)*255u/240000u;
  unsigned uv[60];
  for(int i=0;i<2*r;i++) uv[i]=i*32/r;
  for(int i=0;i<2*r;i++) for(int j=0;j<2*r;j++) {
    uint32_t c=tex_get(&tgt_ring,uv[i],uv[j]);
    if(c&255) blend_ov_rgba(dst,x+i-r,y+j-r,255,252,244,div255((c&255)*fade));
  }
}

void art_burst(uint16_t *dst, int x, int y, int dt) {
  if(dt<0 || dt>=450000) return;
  int ms=dt/1000;
  if(ms>=60) {
    int r=ms<200 ? 6+(ms-60)*43/140 : 49+(ms-200)*18/250;
    unsigned fade=ms<115 ? (ms-60)*255/55 : (450-ms)*255/335;
    unsigned map[136];
    for(int i=0;i<2*r;i++) map[i]=(2*i+1)*FX_SIDE/(4*r);
    for(int i=0;i<2*r;i++) {
      const uint32_t *column=bubble[map[i]];
      for(int j=0;j<2*r;j++){
        uint32_t p=column[map[j]];
        if(!p) continue;
        blend_ov_rgba(dst,x+i-r,y+j-r,p>>24,(p>>16)&255,(p>>8)&255,div255((p&255)*fade));
      }
    }
  }
  if(ms>=225) return;
  int radius=ms<90 ? 12+ms*38/90 : 50-(ms-90)*25/135;
  unsigned fade=ms<96 ? 255 : (225-ms)*255/129;
  float angle=ms<85 ? 0.f : (ms-85)*.008f;
  int cs=lroundf(cosf(angle)*256*56/radius);
  int sn=lroundf(sinf(angle)*256*56/radius);
  for(int i=-radius;i<=radius;i++) for(int j=-radius;j<=radius;j++) {
    int u=56+((cs*i+sn*j)>>8),v=56+((cs*j-sn*i)>>8);
    if((unsigned)u>=FX_SIDE || (unsigned)v>=FX_SIDE) continue;
    unsigned a=flash[u][v];
    if(a) blend_ov_rgba(dst,x+i,y+j,255,250,255,div255(a*fade));
  }
  if(ms<175 && tgt_glow.pixels && tgt_glow.w==64 && tgt_glow.h==64) {
    int r=10+ms/4;
    unsigned sample[112];
    for(int i=0;i<2*r;i++) sample[i]=i*64/(2*r);
    for(int i=0;i<2*r;i++) for(int j=0;j<2*r;j++){
      uint32_t c=tex_get(&tgt_glow,sample[i],sample[j]);
      if(c&255) blend_ov_rgba(dst,x+i-r,y+j-r,255,255,232,div255((c&255)*fade));
    }
  }
}

// Project the HOM_00 layers onto the menu HUD. Time is independent of FPS.
void ui_teleport(uint16_t *top,unsigned ms) {
  if (!ms || ms>=TELEPORT_MS) return;
  float t=ms*.001f, travel=4*t;
  if (sweep[3][0]>0) {
    unsigned k=0;
    while (k<2 && t>sweep[k+1][0]) k++;
    float u=(t-sweep[k][0])/(sweep[k+1][0]-sweep[k][0]);
    travel=sweep[k][1]+u*(sweep[k+1][1]-sweep[k][1]);
  }
  int shift=(int)(travel*60);
  unsigned old=judge_alpha;
  judge_alpha=ms<170 ? ms*220/170 : 220;
  for (int i=0;i<2;i++) {
    int x=i?248:48;
    blit(top,240,x,32+i*74,104,82,&arrival[3],0,0,128,128);
    blit(top,240,i?276:70,18,62,204,&arrival[0],0,(shift+i*50)%65,128,192);
  }
  for (int i=0;i<3;i++) {
    int y=28+(int)((ms*3/20+i*63)%164);
    int offset=(shift+i*81)%256;
    blit(top,240,72,y,256-offset,23,&arrival[1],offset,0,256-offset,64);
    if (offset) blit(top,240,328-offset,y,offset,23,&arrival[1],0,0,offset,64);
  }
  judge_alpha=old;
  if (ms<=630) return;
  int radius=8+(int)(travel*23);
  unsigned level=ms<1000 ? (ms-630)*255/370 : 255;
  for (int x=200-radius-48;x<200+radius+48;x++) {
    if ((unsigned)x>=400) continue;
    int edge=radius-abs(x-200);
    for (int y=17;y<224;y++) {
      unsigned glow=0;
      if (arrival[2].pixels && arrival[2].w==128 && arrival[2].h==128)
        glow=tex_get(&arrival[2],127-abs(edge)*2%128,127-abs(y-120))&255;
      unsigned a=edge>=0 ? 255 : glow*(48+edge)/48;
      if (!a) continue;
      unsigned i=x*240+239-y;
      unsigned white=edge>36?31:edge>0?edge*31/36:0;
      top[i]=(white<<11)|(63<<5)|31;
      ui_alpha[i]=a*level/255;
    }
  }
}
