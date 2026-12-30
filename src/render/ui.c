#include "ui.h"
#include "game/shop_data.h"
#include "art.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool transparent_play;
static uint16_t *fb;
static int width = 320;

extern uint8_t ui_alpha[400 * 240];
extern uint8_t hit_alpha[400 * 240];
extern bool ui_alpha_mode;

/* Project Mirai 3DS RGB565 Palette */
enum {
  C_CREAM = 0xf7be,
  C_CREAM_ALT = 0xe79d,
  C_DOT = 0xbefb,
  C_WHITE = 0xffff,
  C_CARD_INNER = 0xe79e,
  C_SHADOW = 0xc6da,
  C_BORDER_SOFT = 0x9eda,
  C_NAVY = 0x1988,
  C_NAVY_DARK = 0x1106,
  C_NAVY_FRAME = 0x1085,
  C_SLATE = 0x5bb0,
  C_TRACK = 0x19c9,
  C_TEAL = 0x3e37,
  C_TEAL_HI = 0x7f3b,
  C_TEAL_LO = 0x14d2,
  C_HEADER_SHAD = 0x0bce,
  C_TEAL_PRESS = 0x5ed9,
  C_TEAL_SOFT = 0xdfbe,
  C_TEAL_GLOW = 0xaf9d,
  C_PINK = 0xf312,
  C_PINK_LO = 0xc1cd,
  C_PINK_PRESS = 0xf455,
  C_VIOLET = 0x7ab8,
  C_VIOLET_LO = 0x51b2,
  C_VIOLET_PRESS = 0x9bda,
  C_GOLD = 0xfea9,
  C_GOLD_LO = 0xc4c2,
  C_CORAL_WARN = 0xea8a,
  C_DIS_BG = 0xdf3c,
  C_DIS_FG = 0x8d14,
  C_LIFE_MINT = 0x3f17,
  C_LIFE_MINT_HI = 0x97bb,
  C_LIFE_RED = 0xfa4b,
  PAD_DIV_OUTER = 0xd77d,
  BG_DARK = 0x1085
};

static const uint16_t pad_base[4] = {0x25d5, 0xfb31, 0x357e, 0xdafa};
static const uint16_t pad_dot[4] = {0x2e37, 0xfc13, 0x461f, 0xeb9d};
static const uint16_t pad_hi[4] = {0x7f59, 0xfd17, 0x969f, 0xfd9d};
static const uint16_t pad_ring[4] = {0x0c6e, 0xc98c, 0x1b97, 0xb173};
static const uint16_t pad_badge[4] = {0x0551, 0xe1cd, 0x1c3c, 0xc9f5};
static const uint16_t pad_press[4] = {0x5759, 0xfc55, 0x763f, 0xfc5d};
static const uint16_t diff_col[4] = {0x4508, 0x2dbe, 0xfc60, 0xe8ec};
static const uint16_t rank_col[6] = {0xea8a, 0x7c93, 0x453e,
                                     0x263b, 0xea0f, 0xfd24};
static const char *const pad_labels[4] = {"X", "A", "B", "Y"};
static const char *const diff_short[4] = {"EASY", "NORM", "HARD", "EXTR"};
static const char *const rank_short[6] = {"MISS",  "CHEAP", "STD",
                                          "GREAT", "EXCL",  "PERF"};

/* Shared Hitbox Tables (1:1 visual <-> ui_touch alignment) */
typedef struct {
  int16_t x, y, w, h;
  unsigned key;
} UiBtn;

static const UiBtn k_dpad[4] = {
    {6, 183, 74, 26, 16},    /* UP */
    {84, 183, 74, 26, 64},   /* DOWN */
    {162, 183, 74, 26, 128}, /* LEFT */
    {240, 183, 74, 26, 32},  /* RIGHT */
};
static const UiBtn boot_skip[2] = {
    {8,107,148,26,2}, {164,107,148,26,4}
};
static const UiBtn k_ab[2] = {
    {8, 212, 148, 25, 2},   /* A OK */
    {164, 212, 148, 25, 4}, /* B BACK */
};
static const UiBtn k_ctx[2] = {
    {8, 127, 148, 25, 0},
    {164, 127, 148, 25, 0},
};
static const UiBtn k_menu_off[2] = {
    {8, 156, 89, 20, 8},   /* Y -5ms */
    {223, 156, 89, 20, 1}, /* X +5ms */
};

static inline bool btn_hit(const UiBtn *b, int x, int y) {
  return x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h;
}

/* Per-framebuffer dirty tracking (handles 3DS double-buffering) */
enum { CACHE_NONE = 0, CACHE_PAD, CACHE_MENU, CACHE_BOOT };
static uint16_t bg_cache[320 * 240];
static int cache_kind = CACHE_NONE;
static uint16_t pad_btn[2][4][56 * 56];
static uint32_t scene_epoch = 1;

typedef struct {
  uint16_t *ptr;
  uint32_t epoch;
  int mode;
  uint32_t sig;
  unsigned pad_keys;
  int life_px;
  int prog_px;
  uint8_t flags;
  uint8_t life_pct;
} BufState;

static BufState buf_state[2];
static int dirty_x0 = 320, dirty_x1 = 0;

static inline void mark_dirty(int x, int w) {
  int r = x + w;
  if (x < 0)
    x = 0;
  if (r > 320)
    r = 320;
  if (x < r) {
    if (x < dirty_x0)
      dirty_x0 = x;
    if (r > dirty_x1)
      dirty_x1 = r;
  }
}

bool ui_bottom_dirty(int *x0, int *x1) {
  if (dirty_x0 >= dirty_x1)
    return false;
  if (x0)
    *x0 = dirty_x0;
  if (x1)
    *x1 = dirty_x1;
  return true;
}

static BufState *get_buf_state(uint16_t *ptr) {
  for (int i = 0; i < 2; i++)
    if (buf_state[i].ptr == ptr)
      return &buf_state[i];
  int slot = buf_state[0].ptr ? (buf_state[1].ptr ? 0 : 1) : 0;
  memset(&buf_state[slot], 0, sizeof buf_state[slot]);
  buf_state[slot].ptr = ptr;
  return &buf_state[slot];
}

/* Column-major fast drawing primitives */
static void rect(int x, int y, int w, int h, unsigned c) {
  int r = x + w, b = y + h;
  if (r > width)
    r = width;
  if (b > 240)
    b = 240;
  if (x < 0)
    x = 0;
  if (y < 0)
    y = 0;
  if (x >= r || y >= b)
    return;
  uint16_t col = (uint16_t)c;
  for (int i = x; i < r; i++) {
    uint16_t *d = fb + 240 * i + 240 - b;
    for (int j = y; j < b; j++)
      *d++ = col;
  }
}

static int corner_inset(int r, int d) {
  static const uint8_t tab[9][9] = {{0},
                                    {0},
                                    {1},
                                    {2, 1},
                                    {2, 1, 0},
                                    {3, 1, 1, 0},
                                    {4, 2, 1, 1, 0},
                                    {4, 2, 1, 1, 0, 0},
                                    {5, 3, 2, 1, 1, 0, 0}};
  if (r < 2 || d < 0 || d >= r)
    return 0;
  if (r > 8)
    r = 8;
  return d < r - 1 ? tab[r][d] : 0;
}

static void round_rect(int x, int y, int w, int h, int r, unsigned c) {
  if (w <= 0 || h <= 0)
    return;
  if (r > w / 2)
    r = w / 2;
  if (r > h / 2)
    r = h / 2;
  if (r > 8)
    r = 8;
  for (int i = 0; i < w; i++) {
    int ins = 0;
    if (i < r)
      ins = corner_inset(r, i);
    else if (i >= w - r)
      ins = corner_inset(r, w - 1 - i);
    rect(x + i, y + ins, 1, h - 2 * ins, c);
  }
}

static void round_rect_border(int x, int y, int w, int h, int r, int bp,
                              unsigned fill, unsigned border) {
  round_rect(x, y, w, h, r, border);
  round_rect(x + bp, y + bp, w - 2 * bp, h - 2 * bp, r > bp ? r - bp : 0, fill);
}

static void disc(int x, int y, int r, unsigned c) {
  int dx = r;
  for (int i = 0; i <= r; i++) {
    while (dx * dx + i * i > r * r)
      dx--;
    rect(x - i, y - dx, 1, 2 * dx + 1, c);
    if (i)
      rect(x + i, y - dx, 1, 2 * dx + 1, c);
  }
}

static void blit_patch(int x, int y, int w, int h, const uint16_t *src) {
  for (int i = 0; i < w; i++) {
    int xx = x + i;
    if ((unsigned)xx >= 320u)
      continue;
    memcpy(fb + xx * 240 + 240 - y - h, src + i * h, (size_t)h * 2u);
  }
}

static void extract_patch(int x, int y, int w, int h, const uint16_t *src,
                          uint16_t *dst) {
  for (int i = 0; i < w; i++)
    memcpy(dst + i * h, src + (x + i) * 240 + 240 - y - h, (size_t)h * 2u);
}

/* Crisp 5x7 column-major bitmap font (full uppercase + digits + punctuation) */
static void glyph5x7(int x, int y, char ch, int s, unsigned color) {
  static const uint8_t font5x7[64][5] = {
      /* 0x20..0x3F */
      {0x00, 0x00, 0x00, 0x00, 0x00}, /*   */
      {0x00, 0x00, 0x5F, 0x00, 0x00}, /* ! */
      {0x00, 0x07, 0x00, 0x07, 0x00}, /* " */
      {0x14, 0x7F, 0x14, 0x7F, 0x14}, /* # */
      {0x24, 0x2A, 0x7F, 0x2A, 0x12}, /* $ */
      {0x23, 0x13, 0x08, 0x64, 0x62}, /* % */
      {0x36, 0x49, 0x55, 0x22, 0x50}, /* & */
      {0x00, 0x05, 0x03, 0x00, 0x00}, /* ' */
      {0x00, 0x1C, 0x22, 0x41, 0x00}, /* ( */
      {0x00, 0x41, 0x22, 0x1C, 0x00}, /* ) */
      {0x14, 0x08, 0x3E, 0x08, 0x14}, /* * */
      {0x08, 0x08, 0x3E, 0x08, 0x08}, /* + */
      {0x00, 0x50, 0x30, 0x00, 0x00}, /* , */
      {0x08, 0x08, 0x08, 0x08, 0x08}, /* - */
      {0x00, 0x60, 0x60, 0x00, 0x00}, /* . */
      {0x20, 0x10, 0x08, 0x04, 0x02}, /* / */
      {0x3E, 0x51, 0x49, 0x45, 0x3E}, /* 0 */
      {0x00, 0x42, 0x7F, 0x40, 0x00}, /* 1 */
      {0x42, 0x61, 0x51, 0x49, 0x46}, /* 2 */
      {0x21, 0x41, 0x45, 0x4B, 0x31}, /* 3 */
      {0x18, 0x14, 0x12, 0x7F, 0x10}, /* 4 */
      {0x27, 0x45, 0x45, 0x45, 0x39}, /* 5 */
      {0x3C, 0x4A, 0x49, 0x49, 0x30}, /* 6 */
      {0x01, 0x71, 0x09, 0x05, 0x03}, /* 7 */
      {0x36, 0x49, 0x49, 0x49, 0x36}, /* 8 */
      {0x06, 0x49, 0x49, 0x29, 0x1E}, /* 9 */
      {0x00, 0x36, 0x36, 0x00, 0x00}, /* : */
      {0x00, 0x56, 0x36, 0x00, 0x00}, /* ; */
      {0x08, 0x14, 0x22, 0x41, 0x00}, /* < */
      {0x14, 0x14, 0x14, 0x14, 0x14}, /* = */
      {0x00, 0x41, 0x22, 0x14, 0x08}, /* > */
      {0x02, 0x01, 0x51, 0x09, 0x06}, /* ? */
      /* 0x40..0x5F */
      {0x32, 0x49, 0x79, 0x41, 0x3E}, /* @ */
      {0x7E, 0x11, 0x11, 0x11, 0x7E}, /* A */
      {0x7F, 0x49, 0x49, 0x49, 0x36}, /* B */
      {0x3E, 0x41, 0x41, 0x41, 0x22}, /* C */
      {0x7F, 0x41, 0x41, 0x22, 0x1C}, /* D */
      {0x7F, 0x49, 0x49, 0x49, 0x41}, /* E */
      {0x7F, 0x09, 0x09, 0x09, 0x01}, /* F */
      {0x3E, 0x41, 0x49, 0x49, 0x7A}, /* G */
      {0x7F, 0x08, 0x08, 0x08, 0x7F}, /* H */
      {0x00, 0x41, 0x7F, 0x41, 0x00}, /* I */
      {0x20, 0x40, 0x41, 0x3F, 0x01}, /* J */
      {0x7F, 0x08, 0x14, 0x22, 0x41}, /* K */
      {0x7F, 0x40, 0x40, 0x40, 0x40}, /* L */
      {0x7F, 0x02, 0x0C, 0x02, 0x7F}, /* M */
      {0x7F, 0x04, 0x08, 0x10, 0x7F}, /* N */
      {0x3E, 0x41, 0x41, 0x41, 0x3E}, /* O */
      {0x7F, 0x09, 0x09, 0x09, 0x06}, /* P */
      {0x3E, 0x41, 0x51, 0x21, 0x5E}, /* Q */
      {0x7F, 0x09, 0x19, 0x29, 0x46}, /* R */
      {0x46, 0x49, 0x49, 0x49, 0x31}, /* S */
      {0x01, 0x01, 0x7F, 0x01, 0x01}, /* T */
      {0x3F, 0x40, 0x40, 0x40, 0x3F}, /* U */
      {0x1F, 0x20, 0x40, 0x20, 0x1F}, /* V */
      {0x3F, 0x40, 0x38, 0x40, 0x3F}, /* W */
      {0x63, 0x14, 0x08, 0x14, 0x63}, /* X */
      {0x07, 0x08, 0x70, 0x08, 0x07}, /* Y */
      {0x61, 0x51, 0x49, 0x45, 0x43}, /* Z */
      {0x00, 0x7F, 0x41, 0x41, 0x00}, /* [ */
      {0x02, 0x04, 0x08, 0x10, 0x20}, /* \ */
      {0x00, 0x41, 0x41, 0x7F, 0x00}, /* ] */
      {0x04, 0x02, 0x01, 0x02, 0x04}, /* ^ */
      {0x40, 0x40, 0x40, 0x40, 0x40}, /* _ */
  };
  unsigned c = (unsigned char)toupper((unsigned char)ch);
  if (c < 0x20u || c > 0x5Fu)
    return;
  const uint8_t *col = font5x7[c - 0x20u];
  for (int i = 0; i < 5; i++) {
    uint8_t bits = col[i];
    for (int j = 0; j < 7; j++)
      if (bits & (1u << j))
        rect(x + i * s, y + j * s, s, s, color);
  }
}

static void text(int x, int y, int s, const char *p, unsigned color) {
  if (!p)
    return;
  for (; *p; p++, x += 6 * s)
    glyph5x7(x, y, *p, s, color);
}

static void text_shadow(int x, int y, int s, const char *p, unsigned color,
                        unsigned shad) {
  text(x + 1, y + 1, s, p, shad);
  text(x, y, s, p, color);
}

static void text_center(int cx, int y, int s, const char *p, unsigned color) {
  if (!p)
    return;
  int len = (int)strlen(p);
  int tw = len > 0 ? len * 6 * s - s : 0;
  text(cx - tw / 2, y, s, p, color);
}

static void chevron(int cx, int cy, int dir, unsigned col, unsigned shad) {
  /* dir: 0=UP, 1=RIGHT, 2=DOWN, 3=LEFT */
  for (int layer = 0; layer < 2; layer++) {
    int ox = layer == 0 ? 1 : 0;
    int oy = layer == 0 ? 1 : 0;
    unsigned c = layer == 0 ? shad : col;
    for (int t = 0; t <= 4; t++) {
      if (dir == 0)
        rect(cx - t + ox, cy - 2 + t + oy, 2 * t + 1, 1, c);
      else if (dir == 2)
        rect(cx - t + ox, cy + 2 - t + oy, 2 * t + 1, 1, c);
      else if (dir == 1)
        rect(cx + 2 - t + ox, cy - t + oy, 1, 2 * t + 1, c);
      else
        rect(cx - 2 + t + ox, cy - t + oy, 1, 2 * t + 1, c);
    }
  }
}

/* Bake Project Mirai rhythm touch pad (static backdrop + 2x4 button patches) */
static bool pad_classic;
static void pad_symbol(int k, int pressed, uint16_t shadow) {
  // White face-button outlines, rendered once for each cached touch state.
  for (int layer=1;layer>=0;--layer)
    for (int y=-15;y<=15;y++) for (int x=-15;x<=15;x++) {
      int ax=abs(x),ay=abs(y),d=x*x+y*y;
      bool ink;
      switch(k) {
        case 0: ink=y>=-14 && y<=10 && 7*ax<=4*(y+14) &&
                    (y>=7 || 7*ax>=4*(y+7)); break;
        case 1: ink=d>=81 && d<=169; break;
        case 2: ink=ax+ay<=22 && abs(ax-ay)<=2; break;
        default: ink=ax<=11 && ay<=11 && (ax>=8 || ay>=8); break;
      }
      if (ink) fb[(28+x+layer)*56+55-(28+y+pressed+layer)]=layer?shadow:C_WHITE;
    }
}

static void bake_pad_cache(bool classic) {
  pad_classic=classic;
  static const int bx[4] = {160, 248, 160, 72};
  static const int by[4] = {62, 120, 178, 120};
  static const int ax[4] = {160, 288, 160, 32};
  static const int ay[4] = {30, 120, 210, 120};
  uint16_t *old_fb = fb;
  int old_w = width;
  fb = bg_cache;
  width = 320;

  /* Polka-dot 4-wedge zones (y=22..217) */
  for (int i = 0; i < 320; i++) {
    for (int j = 22; j < 218; j++) {
      int a = (i - 160) * 3, b = (j - 120) * 4;
      int k = a > b ? (a > -b ? 1 : 0) : (a > -b ? 2 : 3);
      int d1 = a - b, d2 = a + b;
      if (d1 < 0)
        d1 = -d1;
      if (d2 < 0)
        d2 = -d2;
      int md = d1 < d2 ? d1 : d2;
      uint16_t c;
      if (md <= 10) {
        c = C_WHITE;
      } else if (md <= 13) {
        c = PAD_DIV_OUTER;
      } else {
        // Alternating tiles and inset panel borders. The same slopes are used
        // by touch_key so the visible boundary is also the hit boundary.
        c = ((i/9 + j/9)&1) ? pad_dot[k] : pad_base[k];
        if (md<24 || (md>=32 && md<37)) c=pad_hi[k];
        if (md>=24 && md<28) c=pad_ring[k];
        if (md>90 && (i+30+k*12)%76==0 && (j+13)%43==0) c=C_WHITE;
      }
      fb[i * 240 + 239 - j] = c;
    }
  }
  /* Center hub */
  disc(160, 120, 15, C_WHITE);
  disc(160, 120, 12, C_TEAL);
  disc(160, 120, 10, C_WHITE);
  for (int d = -5; d <= 5; d++) {
    int w = 5 - (d < 0 ? -d : d);
    rect(160 - w / 2, 120 + d, (w & ~1) + 1, 1, C_TEAL);
  }
  /* Properly centered directional chevrons */
  for (int i = 0; i < 4; i++)
    chevron(ax[i], ay[i], i, C_WHITE, pad_ring[i]);
  /* Header bar: SELECT | PROJECT DIVA | START */
  rect(0, 0, 320, 22, C_NAVY);
  rect(0, 0, 320, 1, C_TEAL_HI);
  rect(0, 20, 320, 2, C_TEAL);
  round_rect_border(4, 3, 60, 16, 4, 1, C_TRACK, C_SLATE);
  text_center(34, 7, 1, "SELECT", C_WHITE);
  text_shadow(124, 7, 1, "RHYTHM PAD", C_WHITE, C_HEADER_SHAD);
  round_rect_border(256, 3, 60, 16, 4, 1, C_TEAL_LO, C_TEAL_HI);
  text_center(286, 7, 1, "START", C_WHITE);
  /* Footer bar: progress + life gauge tracks */
  rect(0, 218, 320, 3, C_NAVY_DARK);
  rect(0, 221, 320, 19, C_NAVY);
  text(8, 227, 1, "LIFE", C_TEAL_HI);
  round_rect_border(36, 224, 236, 12, 4, 1, C_TRACK, C_BORDER_SOFT);
  round_rect(276, 224, 38, 12, 4, C_TRACK);

  /* Bake both unpressed and pressed 56x56 button patches */
  for (int p = 0; p < 2; p++) {
    for (int i = 0; i < 4; i++) {
      extract_patch(bx[i] - 28, by[i] - 28, 56, 56, bg_cache, pad_btn[p][i]);
      fb = pad_btn[p][i];
      /* Draw onto a tiny 56x56 column-major patch */
      int cx = 28, cy = 28;
      for (int xx = 0; xx < 56; xx++) {
        for (int yy = 0; yy < 56; yy++) {
          int dx = xx - cx, dy = yy - cy;
          int d2 = dx*dx + dy*dy;
          int sdx = xx - (cx + 1), sdy = yy - (cy + 2);
          int sd2 = sdx*sdx + sdy*sdy;
          uint16_t col = 0;
          bool write = false;
          if (p && d2 <= 26 * 26 && d2 > 24 * 24) {
            col = C_TEAL_GLOW;
            write = true;
          } else if (d2 <= 24 * 24 && d2 > 21 * 21) {
            col = C_WHITE;
            write = true;
          } else if (d2 <= 21 * 21) {
            col = p ? pad_press[i] : pad_badge[i];
            if (dy < -3 && d2 <= 18 * 18) {
              int hd2 = dx * dx + (yy - (cy - 10)) * (yy - (cy - 10));
              if (hd2 <= 15 * 15)
                col = pad_hi[i];
            }
            write = true;
          } else if (!p && sd2 <= 24 * 24) {
            col = pad_ring[i];
            write = true;
          }
          if (write)
            fb[xx * 56 + 55 - yy] = col;
        }
      }
      if (classic) {
        pad_symbol(i,p,pad_ring[i]);
        continue;
      }
      /* Draw bold centered button letter into 56x56 patch */
      int lx = cx - 8, ly = cy - 10 + (i==0?5:0) + (p ? 1 : 0);
      int ch = (unsigned char)pad_labels[i][0];
      static const uint8_t letters[4][5] = {
          {0x63, 0x14, 0x08, 0x14, 0x63}, /* X */
          {0x7E, 0x11, 0x11, 0x11, 0x7E}, /* A */
          {0x7F, 0x49, 0x49, 0x49, 0x36}, /* B */
          {0x07, 0x08, 0x70, 0x08, 0x07}, /* Y */
      };
      int li = ch == 'X' ? 0 : ch == 'A' ? 1 : ch == 'B' ? 2 : 3;
      for (int c_i = 0; c_i < 5; c_i++) {
        for (int r_i = 0; r_i < 7; r_i++) {
          if (!(letters[li][c_i] & (1u << r_i)))
            continue;
          for (int sx = 0; sx < 3; sx++)
            for (int sy = 0; sy < 3; sy++) {
              int px_i = lx + c_i * 3 + sx;
              int py_i = ly + r_i * 3 + sy;
              if (px_i + 1 < 56 && py_i + 1 < 56)
                fb[(px_i + 1) * 56 + 55 - (py_i + 1)] = pad_ring[i];
            }
        }
      }
      for (int c_i = 0; c_i < 5; c_i++) {
        for (int r_i = 0; r_i < 7; r_i++) {
          if (!(letters[li][c_i] & (1u << r_i)))
            continue;
          for (int sx = 0; sx < 3; sx++)
            for (int sy = 0; sy < 3; sy++) {
              int px_i = lx + c_i * 3 + sx;
              int py_i = ly + r_i * 3 + sy;
              if (px_i < 56 && py_i < 56)
                fb[px_i * 56 + 55 - py_i] = C_WHITE;
            }
        }
      }
    }
  }

  fb = old_fb;
  width = old_w;
  cache_kind = CACHE_PAD;
  scene_epoch++;
}

static void bake_menu_cache(void) {
  for (int i = 0; i < 320; i++) {
    for (int j = 0; j < 240; j++) {
      bool alt = (((i >> 3) + (j >> 3)) & 1) != 0;
      uint16_t c = alt ? C_CREAM_ALT : C_CREAM;
      if (alt && (i & 7) >= 3 && (i & 7) <= 4 && (j & 7) >= 3 && (j & 7) <= 4)
        c = C_DOT;
      bg_cache[i * 240 + 239 - j] = c;
    }
  }
  cache_kind = CACHE_MENU;
  scene_epoch++;
}

static void draw_life_span(int x0, int x1, int lw, uint16_t fill, uint16_t hi) {
  for (int i = x0; i < x1; i++) {
    bool on = i < lw;
    rect(38 + i, 226, 1, 2, on ? hi : C_TRACK);
    rect(38 + i, 228, 1, 6, on ? fill : C_TRACK);
  }
}

static void pad(Game *g, unsigned keys) {
  static const int bx[4] = {160, 248, 160, 72};
  static const int by[4] = {62, 120, 178, 120};
  if (cache_kind != CACHE_PAD || pad_classic != !!g->save.psp_notes)
    bake_pad_cache(g->save.psp_notes);
  BufState *st = get_buf_state(fb);
  unsigned pk = keys & 0x0Fu;
  int prog = g->pv_state.progress;
  if (prog < 0)
    prog = 0;
  if (prog > 100)
    prog = 100;
  int prog_px = prog * 320 / 100;
  int life_px = (int)(g->life * 232u / 255u);
  if (life_px > 232)
    life_px = 232;
  uint8_t flags =
      (uint8_t)((g->pv_state.chance ? 1u : 0u) | (g->life < 64u ? 2u : 0u));
  uint8_t lpct = (uint8_t)(g->life * 100u / 255u);
  uint16_t pcol = (flags & 1u) ? C_GOLD : C_TEAL;
  uint16_t lcol = (flags & 2u)   ? C_LIFE_RED
                  : (flags & 1u) ? C_GOLD
                                 : C_LIFE_MINT;
  uint16_t lhi = (flags & 2u)   ? C_CORAL_WARN
                 : (flags & 1u) ? C_WHITE
                                : C_LIFE_MINT_HI;

  bool full = (st->epoch != scene_epoch);
  if (full) {
    memcpy(fb, bg_cache, sizeof bg_cache);
    for (int i = 0; i < 4; i++)
      blit_patch(bx[i] - 28, by[i] - 28, 56, 56, pad_btn[(pk >> i) & 1u][i]);
    rect(0, 218, prog_px, 3, pcol);
    draw_life_span(0, 232, life_px, lcol, lhi);
    round_rect(276, 224, 38, 12, 4, C_TRACK);
    if (flags & 1u)
      text_center(295, 227, 1, "CH!", C_GOLD);
    else {
      char buf[8];
      snprintf(buf, sizeof buf, "%u%%", lpct);
      text_center(295, 227, 1, buf, (flags & 2u) ? C_CORAL_WARN : C_WHITE);
    }
    mark_dirty(0, 320);
  } else {
    unsigned diff = pk ^ st->pad_keys;
    for (int i = 0; i < 4; i++) {
      if ((diff >> i) & 1u) {
        blit_patch(bx[i] - 28, by[i] - 28, 56, 56, pad_btn[(pk >> i) & 1u][i]);
        mark_dirty(bx[i] - 28, 56);
      }
    }
    if (((flags ^ st->flags) & 1u)) {
      rect(0, 218, prog_px, 3, pcol);
      rect(prog_px, 218, 320 - prog_px, 3, C_NAVY_DARK);
      mark_dirty(0, 320);
    } else if (prog_px != st->prog_px) {
      int a = prog_px < st->prog_px ? prog_px : st->prog_px;
      int b = prog_px > st->prog_px ? prog_px : st->prog_px;
      rect(a, 218, b - a, 3, prog_px > st->prog_px ? pcol : C_NAVY_DARK);
      mark_dirty(a, b - a);
    }
    if (flags != st->flags) {
      draw_life_span(0, 232, life_px, lcol, lhi);
      mark_dirty(38, 232);
    } else if (life_px != st->life_px) {
      int a = life_px < st->life_px ? life_px : st->life_px;
      int b = life_px > st->life_px ? life_px : st->life_px;
      draw_life_span(a, b, life_px, lcol, lhi);
      mark_dirty(38 + a, b - a);
    }
    if (lpct != st->life_pct || ((flags ^ st->flags) & 3u)) {
      round_rect(276, 224, 38, 12, 4, C_TRACK);
      if (flags & 1u)
        text_center(295, 227, 1, "CH!", C_GOLD);
      else {
        char buf[8];
        snprintf(buf, sizeof buf, "%u%%", lpct);
        text_center(295, 227, 1, buf, (flags & 2u) ? C_CORAL_WARN : C_WHITE);
      }
      mark_dirty(276, 38);
    }
  }
  st->epoch = scene_epoch;
  st->mode = PLAY;
  st->pad_keys = pk;
  st->life_px = life_px;
  st->prog_px = prog_px;
  st->flags = flags;
  st->life_pct = lpct;
}

static void pill_btn(const UiBtn *b, const char *badge, const char *label,
                     uint16_t face, uint16_t bevel, uint16_t press_face,
                     bool pressed, bool enabled) {
  uint16_t fcol = !enabled ? C_DIS_BG : pressed ? press_face : face;
  uint16_t bcol = !enabled ? C_SHADOW : bevel;
  uint16_t tcol = !enabled ? C_DIS_FG : C_WHITE;
  int dy = pressed && enabled ? 2 : 0;
  if (!pressed && enabled)
    round_rect(b->x, b->y + 2, b->w, b->h, 7, bcol);
  round_rect_border(b->x, b->y + dy, b->w, b->h, 7, 1, fcol,
                    pressed && enabled ? C_WHITE : bcol);
  if (badge && badge[0]) {
    int cx = b->x + 15, cy = b->y + dy + b->h / 2;
    disc(cx, cy, 8, enabled ? C_WHITE : C_BORDER_SOFT);
    text_center(cx, cy - 3, 1, badge, enabled ? fcol : C_DIS_FG);
    text_center(b->x + 24 + (b->w - 28) / 2, b->y + dy + (b->h - 7) / 2, 1,
                label, tcol);
  } else {
    text_center(b->x + b->w / 2, b->y + dy + (b->h - 7) / 2, 1, label, tcol);
  }
}

static void menu_header(const char *title, const char *chip, uint16_t chip_fg) {
  rect(0, 0, 320, 24, C_TEAL);
  rect(0, 0, 320, 2, C_TEAL_HI);
  rect(0, 22, 320, 2, C_TEAL_LO);
  round_rect(6, 4, 22, 16, 4, C_WHITE);
  text_center(17, 9, 1, "01", C_TEAL_LO);
  text_shadow(34, 9, 1, title, C_WHITE, C_HEADER_SHAD);
  if (chip && chip[0]) {
    round_rect(236, 4, 78, 16, 6, C_NAVY);
    text_center(275, 9, 1, chip, chip_fg);
  }
}

static void info_card(uint16_t border_col) {
  round_rect(12, 32, 300, 92, 8, C_SHADOW);
  round_rect_border(10, 29, 300, 92, 8, 2, C_WHITE, border_col);
}

static void draw_dpad(int mode, unsigned keys, bool enabled) {
  static const char *const dn[4] = {"UP", "DN", "LT", "RT"};
  static const char *const dm[4] = {"PV-", "PV+", "DF-", "DF+"};
  static const int cdir[4] = {0, 2, 3, 1};
  for (int i = 0; i < 4; i++) {
    bool active = enabled && (mode != RESULT || i >= 2) && (mode != MENU || i < 2);
    bool pr = active && (keys & k_dpad[i].key) != 0;
    const char *lbl = (mode == MENU || mode == MENU_DIFF) ? dm[i] : dn[i];
    pill_btn(&k_dpad[i], NULL, lbl, C_NAVY, C_NAVY_DARK, C_SLATE, pr, active);
    if (active)
      chevron(k_dpad[i].x + 12, k_dpad[i].y + (pr ? 15 : 13), cdir[i], C_WHITE,
              C_NAVY_DARK);
  }
}

static void draw_ab(const char *a_lbl, const char *b_lbl, unsigned keys,
                    bool a_en, bool b_en) {
  pill_btn(&k_ab[0], "A", a_lbl, C_TEAL, C_TEAL_LO, C_TEAL_PRESS,
           a_en && (keys & 2u), a_en);
  pill_btn(&k_ab[1], "B", b_lbl, C_PINK, C_PINK_LO, C_PINK_PRESS,
           b_en && (keys & 4u), b_en);
}

static uint32_t hash_u32(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

enum ResultControls { RC_WAIT, RC_COUNT, RC_STAMP, RC_READY };
static enum ResultControls result_controls(const Game *g) {
  unsigned panel=(g->result_phase1_ms ? g->result_phase1_ms : 3000u)+2750u;
  if (g->result_ms < panel) return RC_WAIT;
  if (g->result_skip || g->result_ms >= panel+2300u) return RC_READY;
  return g->result_ms < panel+1300u ? RC_COUNT : RC_STAMP;
}

static uint32_t menu_sig(const Game *g, int mode, unsigned keys) {
  uint32_t h = 2166136261u;
  h = hash_u32(h, (uint32_t)mode);
  h = hash_u32(h, keys);
  h = hash_u32(h, g->locked_row);
  h = hash_u32(h, (uint32_t)g->sel);
  h = hash_u32(h, (uint32_t)g->diff);
  h = hash_u32(h, (uint32_t)g->mod_sel);
  h = hash_u32(h, (uint32_t)(g->save.audio_offset_ms + 500));
  h = hash_u32(h, (uint32_t)g->save.no_fail);
  h = hash_u32(h, g->save.psp_notes);
  h = hash_u32(h, (uint32_t)g->save.lang);
  h = hash_u32(h, (uint32_t)g->save.autosave);
  h = hash_u32(h, (uint32_t)(g->picker*4+g->cursor));
  h = hash_u32(h, (uint32_t)g->onboard_step);
  h = hash_u32(h, (uint32_t)g->onboard_msg);
  h = hash_u32(h, g->slot_confirm);
  if (g->picker) h=hash_u32(h,g->occupied[g->cursor]);
  h = hash_u32(h, (uint32_t)(g->preview_muted ? 1 : 0));
  h = hash_u32(h, (uint32_t)g->home_sel);
  h = hash_u32(h, (uint32_t)g->manual_save);
  h = hash_u32(h, (uint32_t)g->rhythm_sel);
  h = hash_u32(h, (uint32_t)(g->title_menu ? 1 : 0));
  h = hash_u32(h, (uint32_t)g->title_sel);
  h = hash_u32(h, (uint32_t)g->confirm_sel);
  h = hash_u32(h, (uint32_t)g->hit_se);
  h = hash_u32(h, (uint32_t)g->option_sel);
  h = hash_u32(h, g->graphics*2 + g->fps60);
  h = hash_u32(h, (uint32_t)g->pause_sel);
  h = hash_u32(h, (uint32_t)(g->room_play ? 1 : 0));
  h = hash_u32(h, (uint32_t)g->note_index);
  h = hash_u32(h, (uint32_t)(g->failed ? 1 : 0));
  h = hash_u32(h, (uint32_t)g->result_sel);
  h = hash_u32(h, (uint32_t)(g->help_open ? 1 : 0));
  h = hash_u32(h, (uint32_t)g->result_skip);
  if (mode == RESULT) {
    h = hash_u32(h, result_controls(g));
    h = hash_u32(h, g->result_rank);
    h = hash_u32(h, g->new_record);
    h = hash_u32(h, g->best);
  }
  h = hash_u32(h, (unsigned)g->save.total_dp);
  h = hash_u32(h, g->earned_dp);
  h = hash_u32(h, g->score);
  h = hash_u32(h, (uint32_t)g->shop_stage);
  h = hash_u32(h, (uint32_t)g->shop_cat);
  h = hash_u32(h, (uint32_t)g->shop_tab);
  h = hash_u32(h, (uint32_t)g->shop_sel);
  h = hash_u32(h, (uint32_t)g->shop_sub);
  h = hash_u32(h, (uint32_t)g->room_sel);
  h = hash_u32(h, (uint32_t)g->room_menu_sel);
  h = hash_u32(h, (uint32_t)g->room_sub);
  h = hash_u32(h, (uint32_t)g->room_juke_sel);
  h=hash_u32(h,g->timer_value+1440*g->timer_field+2880*g->room_asleep+5760*g->timer_ring);
  h = hash_u32(h, (uint32_t)g->room_track);
  h = hash_u32(h, g->music_menu + 8*g->transport + 64*g->room_paused + 128*g->queue_count);
  h = hash_u32(h, (uint32_t)g->room_theme_sel);
  h = hash_u32(h, (uint32_t)g->room_item_cat);
  h = hash_u32(h, (uint32_t)g->room_item_sel);
  h = hash_u32(h, (uint32_t)g->visual_sel);
  h = hash_u32(h, (uint32_t)(g->room_view_only ? 1 : 0));
  h = hash_u32(h, (uint32_t)g->char_sel);
  h = hash_u32(h, (uint32_t)g->mod_list_sel);
  h = hash_u32(h, (uint32_t)g->rec_sel);
  h = hash_u32(h, (uint32_t)g->rec_sub);
  h = hash_u32(h, (uint32_t)g->edit_sel);
  h = hash_u32(h, (uint32_t)g->edit_mode_choice);
  h = hash_u32(h, (uint32_t)g->edit_sub);
  h = hash_u32(h, (uint32_t)g->edit_kind);
  h = hash_u32(h, (uint32_t)g->edit_snap);
  h = hash_u32(h, (uint32_t)g->edit_cursor_us);
  h = hash_u32(h, (uint32_t)(g->edit_dirty ? 1 : 0));
  h = hash_u32(h, (uint32_t)(g->edit_has_custom ? 1 : 0));
  h = hash_u32(h, (uint32_t)g->chart.count);
  h = hash_u32(h, (uint32_t)(unsigned char)g->edit_msg[0]);
  if (g->chart.count && g->note_index >= 0 &&
      (unsigned)g->note_index < g->chart.count) {
    const Note *en = &g->chart.notes[g->note_index];
    h = hash_u32(h, (uint32_t)en->hit);
    h = hash_u32(h, (uint32_t)((en->kind << 1) | (en->release ? 1 : 0)));
    h = hash_u32(h, (uint32_t)((en->x << 10) | en->y));
  }
  h = hash_u32(h, (uint32_t)g->edit_bpm);
  h = hash_u32(h, (uint32_t)(g->edit_playing ? 1 : 0));
  h = hash_u32(h, (uint32_t)g->adhoc_sel);
  h = hash_u32(h, (uint32_t)g->help_list_sel);
  h = hash_u32(h, (uint32_t)g->help_equipped);
  h = hash_u32(h, (uint32_t)(g->pv_rank_overlay ? 1 : 0));
  h = hash_u32(h, (uint32_t)g->popup_kind);
  h = hash_u32(h, (uint32_t)g->popup_arg);
  h = hash_u32(h, (uint32_t)g->save.pv_bgm_vol);
  h = hash_u32(h, (uint32_t)g->save.sys_bgm_vol);
  h = hash_u32(h, (uint32_t)g->save.se_vol);
  h = hash_u32(h, (uint32_t)g->save.install_data);
  return h;
}

static bool picking, show_delete;
static const UiBtn delete_btn={70,132,180,36,1};
// Equal columns and rows, with the same rectangles used for touch and drawing.
static const UiBtn main_keys[] = {
    {10, 132, 146, 46, 16}, {10, 184, 146, 46, 64},
    {164, 132, 146, 46, 2}, {164, 184, 146, 46, 4}
};
static const UiBtn title_start = {48, 144, 224, 66, 2};
static bool title_open, home_modal;
static void main_controls(int mode, unsigned keys) {
  if (mode == TITLE && !title_open) {
    pill_btn(&title_start, "A", "START", C_TEAL, C_TEAL_LO, C_TEAL_PRESS,
             keys & 2, true);
    return;
  }
  for (int i=0; i<2; ++i) {
    const UiBtn *b=&main_keys[i];
    bool held=(keys & b->key)!=0;
    pill_btn(b, NULL, i ? "DOWN" : "UP", C_NAVY, C_NAVY_DARK, C_SLATE, held, true);
    chevron(b->x+18,b->y+23+2*held,i*2,C_WHITE,C_NAVY_DARK);
  }
  pill_btn(&main_keys[2], "A", "SELECT", C_TEAL, C_TEAL_LO, C_TEAL_PRESS,
           keys & 2, true);
  bool can_back=mode==TITLE || home_modal;
  pill_btn(&main_keys[3], "B", "BACK", C_PINK, C_PINK_LO, C_PINK_PRESS,
           can_back && (keys & 4), can_back);
}
unsigned rhythm_touch_read(RhythmTouch *state, const volatile unsigned *pairs,
                           unsigned latest, unsigned *pressed) {
  state->count=0;
  state->initial=state->zone;
  if (latest >= 8) return state->zone;
  if (!state->ready) {
    state->ready = true;
    state->index = (latest+7)&7;
  }
  while (state->full || state->index != latest) {
    state->full=false;
    unsigned i = state->index = (state->index+1)&7;
    if (!pairs[i*2+1]) {
      if (state->zone) state->changes[state->count++]=0;
      state->zone=0;
      continue;
    }
    unsigned xy=pairs[i*2];
    int x=xy&65535, y=xy>>16;
    if (x>=320 || y>=240) continue;
    unsigned next=ui_touch(PLAY,x,y);
    if (state->zone && next!=state->zone) {
      if ((next | state->zone) & UI_KEY_START) continue;
      // Ignore jitter within a few pixels of a diagonal boundary.
      if (abs(abs(3*(x-160))-abs(4*(y-120))) < 18) continue;
    }
    if (next!=state->zone) {
      *pressed |= next;
      state->changes[state->count++]=next;
    }
    state->zone=next;
  }
  return state->zone;
}

unsigned ui_touch(int mode, int x, int y) {
  if ((unsigned)x >= 320u || (unsigned)y >= 240u)
    return 0;
  if (mode == PLAY) {
    if (x >= 256 && x < 316 && y >= 3 && y < 19)
      return UI_KEY_START;
    return touch_key(x, y);
  }
  if (mode==BOOT) {
    for (int i=0;i<2;i++)
      if (btn_hit(&boot_skip[i],x,y)) return boot_skip[i].key;
    return 0;
  }
  if (mode == NOTICE || mode == OPENING || mode == DEMO)
    return 2;
  if (!front_mode(mode) && mode != RESULT && mode != PAUSED)
    return 0;
  if (mode == TITLE && !title_open)
    return btn_hit(&title_start,x,y) ? title_start.key : 0;
  if (mode == TITLE || mode == HOME) {
    int count = mode == HOME && !home_modal ? 3 : 4;
    for (int i=0; i<count; ++i)
      if (btn_hit(&main_keys[i],x,y)) return main_keys[i].key;
    return 0;
  }
  if (mode==ONBOARD && show_delete && btn_hit(&delete_btn,x,y)) return 1;
  if (btn_hit(&k_ab[0], x, y))
    return 2;
  if (mode != HOME && btn_hit(&k_ab[1], x, y))
    return 4;
  bool dpad_on = !(mode == DATA_INFO || mode == EXTRA || (mode == ONBOARD && !picking));
  if (dpad_on) {
    for (int i = 0; i < 4; i++)
      if (btn_hit(&k_dpad[i], x, y))
        return k_dpad[i].key;
  }
  if (mode == MENU || mode == MENU_DIFF) {
    if (btn_hit(&k_ctx[0], x, y))
      return 256;
    if (btn_hit(&k_ctx[1], x, y))
      return 512;
    if (btn_hit(&k_menu_off[0], x, y))
      return 8;
    if (btn_hit(&k_menu_off[1], x, y))
      return 1;
  } else if (mode == MODULE || mode == MODULE_LIST || mode == SHOP ||
             mode == DETAILS || mode == ROOM_INSIDE || mode == EDIT_SELECT ||
             mode == NOTES) {
    if (btn_hit(&k_ctx[0], x, y))
      return 256;
    if (btn_hit(&k_ctx[1], x, y))
      return 512;
  } else if (mode == PV_START) {
    if (btn_hit(&k_ctx[0], x, y))
      return 8;
    if (btn_hit(&k_ctx[1], x, y))
      return 1;
  } else if (mode == OPTIONS || mode == PAUSED) {
    if (btn_hit(&k_ctx[0], x, y))
      return 128;
    if (btn_hit(&k_ctx[1], x, y))
      return 32;
  }
  return 0;
}

static void draw_menu_bottom(Game *g, int mode, unsigned keys) {
  if (cache_kind != CACHE_MENU)
    bake_menu_cache();
  BufState *st = get_buf_state(fb);
  uint32_t sig = menu_sig(g, mode, keys);
  if (st->epoch == scene_epoch && st->mode == mode && st->sig == sig)
    return;
  memcpy(fb, bg_cache, sizeof bg_cache);
  char line[64], chip[24];
  int sel = g->sel >= 0 && g->sel < 64 ? g->sel : 0;
  int diff = g->diff & 3;
  const SaveSlot *slot = &g->save.slots[sel][diff];

  const char *htitle = "HOME";
  uint16_t card_bdr = C_TEAL;
  uint16_t chip_fg = C_WHITE;
  snprintf(chip, sizeof chip, "%u DP", (unsigned)g->save.total_dp);
  switch (mode) {
  case TITLE:
    htitle = "TITLE";
    strcpy(chip, "EXTEND");
    chip_fg = C_TEAL_HI;
    break;
  case HOME:
    htitle = "HOME";
    break;
  case RHYTHM:
    htitle = "RHYTHM MODE";
    break;
  case MENU:
    htitle = "SONG SELECT";
    strcpy(chip, g->save.no_fail ? "NF ON" : "NF OFF");
    chip_fg = g->save.no_fail ? C_TEAL_HI : C_DIS_FG;
    break;
  case MENU_DIFF:
    htitle = "DIFFICULTY";
    strcpy(chip, g->save.no_fail ? "NF ON" : "NF OFF");
    chip_fg = g->save.no_fail ? C_TEAL_HI : C_DIS_FG;
    break;
  case ONBOARD:
    htitle = g->picker ? "SYSTEM DATA" : g->onboard_step <= 5   ? "DATA TRANSFER"
             : g->onboard_step <= 7 ? "INSTALL SETUP"
                                    : "AUTOSAVE";
    snprintf(chip, sizeof chip, "%d/3",
             g->onboard_step <= 5 ? 1 : (g->onboard_step <= 7 ? 2 : 3));
    if (g->picker) snprintf(chip,sizeof chip,"%d/3",g->cursor+1);
    chip_fg = C_TEAL_HI;
    break;
  case CONFIRM:
    htitle = "CONFIRM";
    break;
  case PV_START:
    htitle = "PV START";
    snprintf(chip, sizeof chip, "SE %d/9", g->hit_se);
    chip_fg = C_TEAL_HI;
    break;
  case MODULE:
    htitle = "CHAR SELECT";
    card_bdr = C_VIOLET;
    break;
  case MODULE_LIST:
    htitle = "MODULES";
    card_bdr = C_VIOLET;
    break;
  case HELP_SELECT:
    htitle = "HELP ITEMS";
    card_bdr = C_GOLD;
    break;
  case SHOP:
    htitle = g->shop_stage == 0 ? "SHOP" : "SHOP ITEMS";
    card_bdr = C_VIOLET;
    break;
  case ROOM:
    htitle = "DIVA ROOM";
    break;
  case ROOM_INSIDE:
    htitle = g->room_sub>=TIMER_SETUP ? "ROOM TIMER" : (g->room_sub == 3 || g->room_sub >= MUSIC_MENU) ? "MUSIC BOX"
             : g->room_sub == 1 ? "ROOM LAYOUT"
             : g->room_sub == 2 ? "PRESENT"
             : g->room_sub == 4 ? "PV GALLERY"
             : g->room_sub == 5 ? "VISUALS"
                                : "ROOM MENU";
    if (g->room_sub==MUSIC_EDIT)
      snprintf(chip, sizeof chip, "%d TRACKS", g->queue_count);
    else strcpy(chip, g->room_paused ? "PAUSED" : g->room_play ? "BGM ON" : "ROOM");
    chip_fg = g->room_play ? C_GOLD : C_TEAL_HI;
    break;
  case RECORDS_SUB:
    htitle = g->rec_sub == 0 ? "OVERALL INFO" : "RECORDS";
    break;
  case EDIT:
    htitle = "EDIT MODE";
    break;
  case EDIT_SELECT:
    htitle = "EDIT SELECT";
    break;
  case NOTES:
    htitle = "EDIT STUDIO";
    break;
  case RECORDS:
    htitle = "PLAY RECORDS";
    break;
  case DETAILS:
    htitle = "RECORD DETAIL";
    break;
  case OPTIONS:
    htitle = "OPTIONS";
    strcpy(chip, g->save.lang ? "LANG EN" : "LANG JP");
    chip_fg = C_TEAL_HI;
    break;
  case LINK_MENU:
    htitle = "AD HOC";
    break;
  case DATA_INFO:
    htitle = "SD DATA";
    break;
  case EXTRA:
    htitle = "EXTRA DATA";
    break;
  case PAUSED:
    htitle = "PAUSED";
    strcpy(chip, "PAUSED");
    chip_fg = C_GOLD;
    card_bdr = C_GOLD;
    break;
  case RESULT:
    htitle = g->failed ? "MISSXTAKE" : "RESULT";
    card_bdr = C_PINK;
    break;
  default:
    break;
  }
  menu_header(htitle, chip, chip_fg);
  info_card(card_bdr);

  bool locked=mode==MENU && g->locked_row;
  if (locked) {
    text_center(160,51,2,"- - - - -",C_NAVY);
    snprintf(line,sizeof line,"LOCKED   %02d / 36",g->locked_row);
    text_center(160,91,1,line,C_SLATE);
  } else if (mode == MENU || mode == MENU_DIFF || mode == CONFIRM ||
      mode == PV_START || mode == RECORDS) {
    round_rect(38, 34, 244, 48, 5, C_NAVY_FRAME);
    if (mode == PV_START) art_card(fb);
    else art_menu_card(fb,sel,g->save.lang);
    round_rect(18, 85, 284, 31, 5, C_CARD_INNER);
    snprintf(line, sizeof line, "PV %03d", g->pv[sel]);
    text(24, 89, 1, line, C_NAVY);
    round_rect(68, 87, 36, 12, 3, diff_col[diff]);
    text_center(86, 90, 1, diff_short[diff], C_WHITE);
    snprintf(line, sizeof line, "*%u", song_stars(sel, diff));
    text(110, 89, 1, line, C_GOLD_LO);
    if (mode == MENU || mode == MENU_DIFF) {
      snprintf(line, sizeof line, "BPM %u", song_bpm(sel));
      text(151, 89, 1, line, C_TEAL);
    }
    unsigned rk = slot->rank < 6 ? slot->rank : 0;
    round_rect(240, 87, 56, 12, 3, slot->plays ? rank_col[rk] : C_DIS_BG);
    text_center(268, 90, 1, slot->plays ? rank_short[rk] : "--",
                slot->plays ? C_WHITE : C_DIS_FG);
    const char *mstr =
        (g->mod_sel > 0 && g->mod_sel <= g->module_count && g->mod_sel <= 192)
            ? g->modules[g->mod_sel - 1]
            : "AUTO";
    if (mode == PV_START)
      snprintf(line, sizeof line, "SE:%d/9  MOD:%s", g->hit_se, mstr);
    else if (mode == RECORDS)
      snprintf(line, sizeof line, "SC:%u  C:%u  %u.%u%%", (unsigned)slot->score,
               slot->best_combo, slot->rate_x100 / 100u,
               (slot->rate_x100 % 100u) / 10u);
    else
      snprintf(line, sizeof line, "MOD:%s  BEST:%u", mstr,
               (unsigned)slot->score);
    text(24, 104, 1, line, C_SLATE);
  } else if (mode == TITLE) {
    text_center(160, 52, 2,
                g->title_menu ? (g->title_sel == 2   ? "GAME DATA INSTALL"
                                 : g->title_sel == 1 ? "LOAD GAME"
                                                     : "NEW GAME")
                              : "PRESS START",
                C_NAVY);
    int available[36];
    snprintf(line, sizeof line, "%d/36 SONGS  |  %u DP",
             career_list(g, available), (unsigned)g->save.total_dp);
    text_center(160, 86, 1, line, C_SLATE);
  } else if (mode == HOME) {
    static const char *const hnames[HOME_COUNT] = {
        "RHYTHM GAME", "CHARACTER",   "DIVA ROOM", "SHOP", "RECORDS",
        "EDIT MODE",   "AD HOC LINK", "OPTIONS",   "SAVE", "RETURN TO TITLE"};
    text_center(160, 52, 2,
                g->manual_save > 0   ? "SAVED"
                : g->manual_save < 0 ? "SAVE FAILED"
                                     : hnames[g->home_sel],
                C_NAVY);
    for (int i = 0; i < HOME_COUNT; i++)
      disc(106 + i * 12, 96, i == g->home_sel ? 4 : 2,
           i == g->home_sel ? C_TEAL : C_BORDER_SOFT);
  } else if (mode == RHYTHM) {
    static const char *const rnames[3] = {"IEVAN POLKKA", "FREE PLAY",
                                          "EXTRA DATA"};
    text_center(160, 54, 2, rnames[g->rhythm_sel % 3], C_NAVY);
    for (int i = 0; i < 3; i++)
      disc(142 + i * 18, 96, i == g->rhythm_sel ? 4 : 2,
           i == g->rhythm_sel ? C_TEAL : C_BORDER_SOFT);
  } else if (mode == SHOP) {
    static const char *const sc_en[4] = {"MODULES", "ROOMS", "ROOM ITEMS",
                                         "HELP ITEMS"};
    if (g->shop_stage == 0) {
      text_center(160, 52, 2, sc_en[g->shop_cat & 3], C_NAVY);
      snprintf(line, sizeof line, "DP: %u   A: OPEN",
               (unsigned)g->save.total_dp);
      text_center(160, 88, 1, line, C_SLATE);
    } else {
      int cat = g->shop_cat & 3;
      int sc = (int)shop_cat_sc_start[cat] +
               (g->shop_tab % (int)shop_cat_sc_cnt[cat]);
      int n = shop_sc_count(sc);
      int cur = g->shop_sel >= n ? (n > 0 ? n - 1 : 0) : g->shop_sel;
      int id = n > 0 ? shop_sc_item_id(sc, cur) : 0;
      bool unl = n > 0 && save_shop_item_unlocked(&g->save, sc, id);
      static const char *const tab_en[15] = {
          "FLOOR", "SHELF", "WALL",  "HELP", "ROOM", "THEME", "MIKU",  "RIN",
          "LEN",   "LUKA",  "KAITO", "MEIKO","NERU", "HAKU",  "SAKINE"};
      snprintf(line, sizeof line, "%s  (%d/%d)", tab_en[sc % 15], cur + 1, n);
      text_center(160, 46, 1, line, C_TEAL);
      if (g->shop_sub == 1)
        text_center(160, 68, 1, "NOT ENOUGH DP", C_PINK);
      else if (g->shop_sub == 3)
        text_center(160, 68, 1, "MAX OWNED", C_PINK);
      else if (g->shop_sub == 2)
        text_center(160, 68, 1, "BUY?  A: YES  B: NO", C_NAVY);
      else if (unl)
        snprintf(line, sizeof line, "%d DP   OWN %d/%d",
                 shop_item_price(sc, id), save_shop_item_stock(&g->save, sc, id),
                 save_shop_item_max(sc)),
            text_center(160, 68, 1, line, C_NAVY);
      else
        text_center(160, 68, 1, "LOCKED", C_SLATE);
      text_center(160, 92, 1, "L/R TAB   UP/DN ITEM   A BUY", C_SLATE);
    }
  } else if (mode == MODULE) {
    int ch = g->char_sel >= 0 && g->char_sel < SHOP_CHARS ? g->char_sel : 0;
    text_center(160, 50, 2, shop_char_en[ch], C_NAVY);
    snprintf(line, sizeof line, "CHAR %d / 9   A: MODULES", ch + 1);
    text_center(160, 88, 1, line, C_SLATE);
  } else if (mode == MODULE_LIST) {
    int ch = g->char_sel >= 0 && g->char_sel < SHOP_CHARS ? g->char_sel : 0;
    int st = shop_char_start[ch], cnt = shop_char_cnt[ch];
    int cur = g->mod_list_sel < 0 ? 0 : g->mod_list_sel >= cnt ? cnt - 1 : g->mod_list_sel;
    int mid = st + cur;
    bool own = save_bit_get(g->save.mod_owned, mid);
    const char *mname = (own && mid >= 0 && mid < g->module_count && mid < 192)
                            ? g->modules[mid]
                            : "LOCKED";
    text_center(160, 50, 2, mname, C_NAVY);
    snprintf(line, sizeof line, "%s  %d/%d  %s", shop_char_en[ch], cur + 1, cnt,
             g->mod_sel == mid + 1 ? "[SET]" : (own ? "A: EQUIP" : ""));
    text_center(160, 88, 1, line, C_SLATE);
  } else if (mode == HELP_SELECT) {
    int hi = g->help_list_sel < 0 ? 0 : g->help_list_sel > 4 ? 4 : g->help_list_sel;
    text_center(160, 50, 1, shop_help_en[hi], C_NAVY);
    snprintf(line, sizeof line, "OWN: %d / 9   %s", g->save.help_stock[hi],
             g->help_equipped == hi + 1 ? "[EQUIPPED]" : "A: TOGGLE");
    text_center(160, 82, 1, line, C_TEAL);
  } else if (mode == ROOM) {
    int r = g->room_sel % 9;
    bool own = (g->save.room_owned & (1u << r)) != 0;
    text_center(160, 50, 2, own ? shop_room_en[r] : "LOCKED", C_NAVY);
    text_center(160, 88, 1, own ? "A: ENTER ROOM" : "BUY IN SHOP", C_SLATE);
  } else if (mode == ROOM_INSIDE) {
    static const char *const rm_en[8] = {"LAYOUT",     "PRESENT",
                                         "MUSIC BOX",  "PV GALLERY",
                                         "VISUALS",    "SLEEP TIMER",
                                         "NAV TIMER",  "WAKE TIMER"};
    text_center(160, 52, 2,
                g->timer_ring ? "ALARM" : g->room_view_only ? "CAMERA VIEW"
                : g->room_sub==MUSIC_EDIT ? "EDIT PLAYLIST"
                : g->room_sub==MUSIC_LIST ? "MUSIC LIST"
                : g->room_sub==MUSIC_PLAYER ? (g->room_paused ? "PAUSED" : g->room_play ? "NOW PLAYING" : "STOPPED")
                : rm_en[g->room_menu_sel % 8],
                C_NAVY);
    text_center(160, 88, 1,
                g->timer_ring ? "PRESS A TO DISMISS" : g->room_sub==TIMER_SETUP ? "UP/DOWN: SET   X: CLEAR" : g->room_view_only ? "X: MENU   C-PAD: MOVE   UP/DN: ZOOM"
                : g->room_sub == 3 ? "LEFT/RIGHT: SELECT   Y: STOP"
                : g->room_sub == MUSIC_EDIT ? "A: ADD/REMOVE   B: DONE"
                : g->room_sub >= MUSIC_MENU ? "UP/DOWN: MOVE   A: SELECT"
                                    : "X: CAMERA   A: OK",
                C_SLATE);
  } else if (mode == RECORDS_SUB) {
    text_center(160, 56, 2,
                g->rec_sub == 0 ? "OVERALL INFO"
                : g->rec_sub == 1 ? "SONG LIST"
                                  : "RECORD VIEW",
                C_NAVY);
    snprintf(line, sizeof line, "CUMULATIVE: %u DP",
             (unsigned)g->save.cumulative_dp);
    text_center(160, 90, 1, line, C_SLATE);
  } else if (mode == EDIT) {
    static const char *const ed_en[3] = {"EDIT MODE", "EDIT PLAY", "EDIT WATCH"};
    text_center(160, 54, 2, ed_en[g->edit_sel % 3], C_NAVY);
    text_center(160, 88, 1, "UP/DN MODE   A: OK", C_SLATE);
  } else if (mode == EDIT_SELECT) {
    static const char *const dl[4] = {"EASY", "NORMAL", "HARD", "EXTREME"};
    snprintf(line, sizeof line, "PV %03d  %s", g->pv[sel], dl[diff]);
    text_center(160, 50, 2, line, C_NAVY);
    text_center(160, 86, 1,
                g->edit_has_custom ? "CUSTOM CHART  [Y: DEL]" : "STOCK CHART",
                g->edit_has_custom ? C_TEAL : C_SLATE);
  } else if (mode == NOTES) {
    static const char *const tn[4] = {"TARGET", "MOVE/ANG", "TYPE/HOLD", "PV/BPM"};
    static const char *const kbtn = "XABY";
    int bpm = (g->edit_bpm >= 60 && g->edit_bpm <= 300) ? g->edit_bpm : 120;
    int beat_us = 60000000 / bpm;
    int bar = (g->edit_cursor_us > 0 ? g->edit_cursor_us : 0) / (beat_us * 4) + 1;
    int beat = ((g->edit_cursor_us > 0 ? g->edit_cursor_us : 0) / beat_us) % 4 + 1;
    snprintf(line, sizeof line, "%s  B%03d:%d  %dBPM%s", tn[g->edit_sub & 3],
             bar, beat, bpm, g->edit_dirty ? " *" : "");
    text_center(160, 44, 1, line, C_NAVY);
    if (g->chart.count && g->note_index >= 0 &&
        (unsigned)g->note_index < g->chart.count) {
      const Note *n = &g->chart.notes[g->note_index];
      const char *kt = n->release     ? "REL"
                       : n->kind >= 8 ? "HOLD"
                       : n->kind >= 4 ? "DBL"
                                      : "NORM";
      if (g->save.psp_notes) {
        snprintf(line,sizeof line,"NOTE %d/%u",g->note_index+1,(unsigned)g->chart.count);
        text_center(105,66,2,line,C_TEAL);
        art_editor_symbol(fb,203,73,n->kind);
        text_center(252,66,2,kt,C_TEAL);
      } else {
        snprintf(line, sizeof line, "NOTE %d/%u  %c %s", g->note_index + 1,
                 (unsigned)g->chart.count, kbtn[n->kind & 3], kt);
        text_center(160, 66, 2, line, C_TEAL);
      }
      snprintf(line, sizeof line, "X:%d Y:%d ANG:%d  %s", n->x, n->y, n->angle,
               g->edit_playing ? "PLAYING" : "SEL:PLAY");
      text_center(160, 96, 1, line, C_SLATE);
    } else if (g->save.psp_notes) {
      text_center(115,74,2,"EMPTY  ADD",C_NAVY);
      art_editor_symbol(fb,194,81,g->edit_kind);
      text_center(244,74,2,g->edit_kind>=8?"HOLD":g->edit_kind>=4?"DBL":"NORM",C_NAVY);
    } else {
      snprintf(line, sizeof line, "EMPTY  ADD:%c%s",
               kbtn[g->edit_kind & 3],
               g->edit_kind >= 8 ? "H" : g->edit_kind >= 4 ? "D" : "N");
      text_center(160, 74, 2, line, C_NAVY);
    }
  } else if (mode == OPTIONS) {
    int win = g->option_sel - 1;
    if (win < 0)
      win = 0;
    if (win > OPTION_COUNT-4)
      win = OPTION_COUNT-4;
    for (int r = 0; r < 4; r++) {
      int i = win + r;
      int ry = 38 + r * 20;
      if (i == 0)
        snprintf(line, sizeof line, "PV BGM: %d", (int)g->save.pv_bgm_vol / 10);
      else if (i == 1)
        snprintf(line, sizeof line, "SYS BGM: %d", (int)g->save.sys_bgm_vol / 10);
      else if (i == 2)
        snprintf(line, sizeof line, "SE VOL: %d", (int)g->save.se_vol / 10);
      else if (i == 3)
        snprintf(line, sizeof line, "AUTOSAVE: %s", g->save.autosave ? "ON" : "OFF");
      else if (i == 4)
        snprintf(line, sizeof line, "INSTALL: %s", g->save.install_data ? "ON" : "OFF");
      else if (i == 5)
        snprintf(line, sizeof line, "IMPORT DATA");
      else if (i == 6)
        snprintf(line, sizeof line, "2ND TRANSFER");
      else if (i == 7)
        snprintf(line, sizeof line, "OFFSET: %+d MS", (int)g->save.audio_offset_ms);
      else if (i == 8)
        snprintf(line, sizeof line, "NO-FAIL: %s", g->save.no_fail ? "ON" : "OFF");
      else if (i == OPT_GRAPHICS)
        snprintf(line,sizeof line,"GRAPHICS: %s",g->graphics==VIDEO_QUALITY?"QUALITY":
                 g->graphics==VIDEO_PERFORMANCE?"PERFORMANCE":"STEREO");
      else if (i == OPT_FPS)
        snprintf(line,sizeof line,"FRAME LIMIT: %d FPS",g->fps60?60:30);
      else if (i == 10)
        snprintf(line, sizeof line, "NOTE STYLE: %s", g->save.psp_notes ? "PSP" : "3DS");
      else
        snprintf(line, sizeof line, "LANGUAGE: %s", g->save.lang ? "EN" : "JP");
      round_rect(22, ry, 276, 16, 4,
                 g->option_sel == i ? C_TEAL : C_CARD_INNER);
      text_center(160, ry + 5, 1, line,
                  g->option_sel == i ? C_WHITE : C_NAVY);
    }
  } else if (mode == ONBOARD) {
    const char *ob_h = g->slot_confirm ? (g->picker==1 ? "OVERWRITE SAVE?" : "DELETE SAVE?") : g->picker ? (g->picker==1 ? "NEW GAME" : "LOAD GAME") : g->onboard_step <= 5   ? "2ND DATA TRANSFER"
                       : g->onboard_step <= 7 ? "INSTALL SETUP"
                                              : "AUTOSAVE SETUP";
    text_center(160, 52, 2, ob_h, C_NAVY);
    const char *ob_s = g->slot_confirm ? "THIS CANNOT BE UNDONE" :
                       g->onboard_msg==2 ? "SAVE DELETED" :
                       g->onboard_msg==4 ? "SLOT UNAVAILABLE" :
                       g->onboard_msg==5 ? "SD CARD ERROR" :
                       g->picker ? "UP / DOWN   CHOOSE SLOT"
                       : g->onboard_msg == 3 ? "SAVE FAILED"
                       : g->onboard_step == 9 ? "CREATE SYSTEM DATA"
                       : g->onboard_step == 5 ? "CANCEL TRANSFER?"
                       : g->onboard_step == 10 ? "CONTINUE OFF?"
                       : "FOLLOW TOP SCREEN";
    text_center(160, 88, 1, ob_s, C_SLATE);
  } else if (mode == DETAILS) {
    unsigned rate = slot->rate_x100 > 10000u ? 10000u : slot->rate_x100;
    snprintf(line, sizeof line, "PV %03d  %s  %s", g->pv[sel], diff_short[diff],
             slot->plays ? rank_short[slot->rank < 6 ? slot->rank : 0] : "--");
    text_center(160, 48, 2, line, C_NAVY);
    snprintf(line, sizeof line, "SC:%u  C:%u  %u.%02u%%  PL:%u",
             (unsigned)slot->score, slot->best_combo, rate / 100u, rate % 100u,
             slot->plays);
    text_center(160, 88, 1, line, C_SLATE);
  } else if (mode == PAUSED) {
    static const char *const pi[3] = {"RESUME", "RETRY", "QUIT TO MENU"};
    for (int i = 0; i < 3; i++) {
      int ry = 40 + i * 24;
      round_rect(28, ry, 264, 19, 5, g->pause_sel == i ? C_TEAL : C_CARD_INNER);
      text_center(160, ry + 6, 1, pi[i], g->pause_sel == i ? C_WHITE : C_NAVY);
    }
  } else if (mode == RESULT) {
    unsigned rk = g->failed ? 0u : (g->result_rank <= 5u ? g->result_rank : 0u);
    round_rect(24, 40, 120, 22, 6, rank_col[rk]);
    text_center(84, 48, 1, g->failed ? "MISSXTAKE" : rank_short[rk], C_WHITE);
    if (g->new_record && !g->failed) {
      round_rect(152, 40, 140, 22, 6, C_GOLD);
      text_center(222, 48, 1, "NEW RECORD!", C_NAVY);
    } else {
      snprintf(line, sizeof line, "+%u DP", g->earned_dp);
      text_center(222, 48, 1, line, C_TEAL_LO);
    }
    unsigned rate = clear_rate_x100(g);
    snprintf(line, sizeof line, "SCORE %u   %u.%02u%%", (unsigned)g->score,
             rate / 100u, rate % 100u);
    text_center(160, 76, 1, line, C_NAVY);
    snprintf(line, sizeof line, "BEST COMBO %u   TOTAL %u DP", g->best,
             (unsigned)g->save.total_dp);
    text_center(160, 96, 1, line, C_SLATE);
  } else {
    text_center(160, 56, 2,
                mode == LINK_MENU   ? "AD HOC N/A"
                : mode == DATA_INFO ? "SD DATA OK"
                                    : "NO EXTRA DATA",
                C_NAVY);
    snprintf(line, sizeof line, "%d SONGS  |  %d MODULES", g->songs,
             g->module_count);
    text_center(160, 92, 1, line, C_SLATE);
  }

  /* Band 3: Context Action Pills */
  if (locked) {
    text_center(160,146,1,"UP / DOWN   SELECT SONG",C_NAVY);
  } else if (mode == MENU || mode == MENU_DIFF) {
    UiBtn b0 = k_ctx[0], b1 = k_ctx[1];
    b0.key = 256;
    b1.key = 512;
    pill_btn(&b0, "L", "HELP ITEM", C_VIOLET, C_VIOLET_LO, C_VIOLET_PRESS,
             (keys & 256u) != 0, true);
    pill_btn(&b1, "R", "CHARACTER", C_VIOLET, C_VIOLET_LO, C_VIOLET_PRESS,
             (keys & 512u) != 0, true);
    pill_btn(&k_menu_off[0], "Y", g->preview_muted ? "MUTE" : "PLAY", C_NAVY,
             C_NAVY_DARK, C_SLATE, (keys & 8u) != 0, true);
    round_rect_border(101, 156, 118, 20, 5, 1, C_WHITE, C_BORDER_SOFT);
    snprintf(line, sizeof line, "ACH %u%%", song_achievement_pct(g));
    text_center(160, 163, 1, line, C_NAVY);
    pill_btn(&k_menu_off[1], "X", "PV WATCH", C_NAVY, C_NAVY_DARK, C_SLATE,
             (keys & 1u) != 0, true);
  } else if (mode == SHOP || mode == MODULE_LIST || mode == DETAILS ||
             mode == ROOM_INSIDE || mode == EDIT_SELECT || mode == NOTES) {
    UiBtn b0 = k_ctx[0], b1 = k_ctx[1];
    b0.key = 256;
    b1.key = 512;
    const char *ll = mode == EDIT_SELECT ? "DIFF -"
                     : mode == NOTES     ? "PREV TOOL"
                                         : "PREV TAB";
    const char *rl = mode == EDIT_SELECT ? "DIFF +"
                     : mode == NOTES     ? "NEXT TOOL"
                                         : "NEXT TAB";
    if (mode == ROOM_INSIDE && (g->room_view_only || g->room_sub != 2)) {
      ll = g->room_view_only ? "MENU" : g->room_sub == 3 ? "PREV TRACK" : "PREV";
      rl = g->room_view_only ? "MENU" : g->room_sub == 3 ? "NEXT TRACK" : "NEXT";
    }
    if (mode==ROOM_INSIDE && g->room_sub==TIMER_SETUP) {
      snprintf(line,sizeof line,"%02d:%02d",g->room_menu_sel==7?g->timer_value/60:g->timer_value,
               g->room_menu_sel==7?g->timer_value%60:0);
      text_center(160,130,2,line,C_NAVY);
    } else if (mode==ROOM_INSIDE && g->room_view_only) {
      text_center(160,137,1,"CIRCLE PAD: CAMERA",C_NAVY);
    } else {
    pill_btn(&b0, "L", ll, C_VIOLET, C_VIOLET_LO, C_VIOLET_PRESS,
             (keys & 256u) != 0, true);
    pill_btn(&b1, "R", rl, C_VIOLET, C_VIOLET_LO, C_VIOLET_PRESS,
             (keys & 512u) != 0, true);
    }
    if (mode==NOTES && g->edit_sub==2 && g->save.psp_notes) {
      for(int i=0;i<4;i++) {
        char key[2]={"XABY"[i],0};
        text(30+72*i,163,1,key,C_NAVY);
        art_editor_symbol(fb,54+72*i,166,i);
      }
    } else text_center(160, 163, 1,
                mode == ROOM_INSIDE && g->room_sub>=TIMER_SETUP ? "A: SET   B: BACK" : mode == ROOM_INSIDE ? (g->room_view_only ? "L+UP: LOCK   SELECT: RESET" : "X: CAMERA   B: BACK")
                : mode == SHOP          ? "A: SELECT/BUY   B: BACK"
                : mode == EDIT_SELECT ? "A: OPEN   Y: DEL   B: BACK"
                : mode == NOTES       ? "ST:TEST   SEL:PLAY/PAUSE"
                                      : "A: OK   B: BACK",
                C_SLATE);
  } else if (mode == PV_START) {
    UiBtn b0 = k_ctx[0], b1 = k_ctx[1];
    b0.key = 8;
    b1.key = 1;
    pill_btn(&b0, "Y", "RANKS", C_VIOLET, C_VIOLET_LO, C_VIOLET_PRESS,
             (keys & 8u) != 0, true);
    pill_btn(&b1, "X", "NEXT SE", C_VIOLET, C_VIOLET_LO, C_VIOLET_PRESS,
             (keys & 1u) != 0, true);
    snprintf(line, sizeof line, "HIT SE %d / 9   A: START", g->hit_se);
    text_center(160, 163, 1, line, C_SLATE);
  } else if (mode == OPTIONS || mode == PAUSED) {
    UiBtn b0 = k_ctx[0], b1 = k_ctx[1];
    b0.key = 128;
    b1.key = 32;
    bool offset = mode == PAUSED || g->option_sel == 7;
    pill_btn(&b0, NULL, offset ? "-5 MS" : "PREV", C_NAVY, C_NAVY_DARK, C_SLATE,
             (keys & 128u) != 0, true);
    pill_btn(&b1, NULL, offset ? "+5 MS" : "NEXT", C_NAVY, C_NAVY_DARK, C_SLATE,
             (keys & 32u) != 0, true);
    snprintf(line, sizeof line, "OFFSET: %+d MS", (int)g->save.audio_offset_ms);
    text_center(160, 163, 1, offset ? line : "UP / DOWN   SELECT OPTION", C_SLATE);
  } else if (mode == RESULT) {
    enum ResultControls phase = result_controls(g);
    const char *hint = phase == RC_WAIT ? "CALCULATING..."
                       : phase == RC_COUNT ? "A / B   SKIP COUNT"
                       : phase == RC_STAMP ? "RESULT..."
                       : g->help_open ? "A / B   CLOSE"
                       : "LEFT/RIGHT SELECT   A OK   B MENU";
    text_center(160, 140, 1, hint, C_NAVY);
  } else if (mode==ONBOARD && show_delete) {
    pill_btn(&delete_btn,"X","DELETE SAVE",C_PINK,C_PINK_LO,C_PINK_PRESS,keys&1,true);
  } else if (mode == TITLE || mode == HOME) {
    main_controls(mode, keys);
  } else {
    const char *hint = mode == RHYTHM    ? "UP / DOWN   SELECT"
                       : mode == NOTES     ? "ST:PLAY  Y:SAVE  L/R:TOOL"
                       : mode == ROOM      ? "UP/DN ROOM   A: OK"
                       : mode == EDIT      ? "UP/DN MODE   A: OK"
                       : mode == EDIT_SELECT ? "UP/DN SONG  L/R:DIFF"
                       : mode == CONFIRM   ? "A: YES   B: NO"
                       : mode == ONBOARD   ? "A: OK / NEXT   B: BACK"
                                           : "A / B   RETURN";
    round_rect_border(14, 134, 292, 34, 6, 1, C_CARD_INNER, C_BORDER_SOFT);
    text_center(160, 148, 1, hint, C_NAVY);
  }

  if (mode != TITLE && mode != HOME) {
    bool dpad_on = !(mode == DATA_INFO || mode == EXTRA || (mode == ONBOARD && !picking));
    enum ResultControls phase = mode == RESULT ? result_controls(g) : RC_READY;
    draw_dpad(mode, keys, dpad_on && phase == RC_READY && !(mode == RESULT && g->help_open));
    const char *a_lbl = mode == PV_START  ? "PLAY"
                        : mode == MODULE_LIST ? "EQUIP"
                        : mode == SHOP    ? (g->shop_stage ? "BUY" : "OPEN")
                        : mode == OPTIONS ? "OK"
                        : mode == PAUSED  ? "OK"
                        : mode == EDIT    ? "OK"
                        : mode == EDIT_SELECT ? "OPEN"
                        : mode == NOTES ? (g->edit_sub == 0   ? "ADD"
                                           : g->edit_sub == 2 ? "BTN A"
                                           : g->edit_sub == 3 ? "CHNC"
                                                              : "OK")
                        : mode == CONFIRM ? "YES"
                        : mode == ONBOARD ? (g->onboard_step == 9 ? "SAVE" : "OK")
                        : mode == ROOM    ? "OK"
                                          : "OK";
    const char *b_lbl = mode == PAUSED    ? "RESUME"
                        : mode == RESULT  ? "MENU"
                        : mode == CONFIRM ? "NO"
                        : mode == NOTES   ? (g->edit_sub == 2 ? "BTN B" : "BACK")
                                          : "BACK";
    if (mode==ROOM_INSIDE) {
      if (g->room_view_only) { a_lbl="MENU"; b_lbl="EXIT"; }
      else if (g->room_sub==3) {
        static const char *const cmd[]={"REPEAT","PREV","STOP","PAUSE","PLAY","NEXT"};
        a_lbl=g->transport==3 && g->room_paused ? "RESUME" : cmd[g->transport];
      } else if (g->room_sub==MUSIC_EDIT) a_lbl="TOGGLE";
      if (g->popup_kind==POPUP_ROOM_TIMER || g->popup_kind==POPUP_ROOM_EXIT || g->popup_kind==POPUP_MUSIC_ENTER ||
          g->popup_kind==POPUP_MUSIC_DELETE) { a_lbl="YES"; b_lbl="NO"; }
    }
    if (mode==ONBOARD && g->slot_confirm) {
      a_lbl=g->picker==1 ? "OVERWRITE" : "DELETE";
      b_lbl="CANCEL";
    }
    if (phase == RC_COUNT) a_lbl = b_lbl = "SKIP";
    if (mode == RESULT && g->help_open) a_lbl = b_lbl = "CLOSE";
    bool enabled = phase == RC_READY || phase == RC_COUNT;
    draw_ab(a_lbl, b_lbl, keys, enabled && !locked, enabled);

  }
  st->epoch = scene_epoch;
  st->mode = mode;
  st->sig = sig;
  mark_dirty(0, 320);
}

void draw(Game *g, int mode, int t, uint16_t *top, uint16_t *bottom,
          unsigned keys) {
  static int previous_mode = -1;
  if (previous_mode != mode) {
    ++scene_epoch;
    previous_mode = mode;
  }
  dirty_x0 = 320;
  dirty_x1 = 0;
  if (mode == LOADING)
    mode = PV_START;
  fb = bottom;
  width = 320;
  if (mode == NOTICE || mode == OPENING || mode == DEMO) {
    memset(bottom, 0, 320 * 240 * 2);
    mark_dirty(0, 320);
    memset(top, 0, 400 * 240 * 2);
    memset(ui_alpha, 0, sizeof ui_alpha);
    memset(hit_alpha, 0, sizeof hit_alpha);
    ui_alpha_mode = transparent_play && (mode == NOTICE);
    if (mode == NOTICE)
      art_notice(top);
    else if (mode == DEMO)
      art_demo(top, (unsigned)t);
    return;
  }
  if (mode == BOOT) {
    ui_alpha_mode = false;
    if (cache_kind != CACHE_MENU)
      bake_menu_cache();
    memcpy(fb, bg_cache, sizeof bg_cache);
    pill_btn(boot_skip,"A","SKIP",C_TEAL,C_TEAL_LO,C_TEAL_PRESS,keys&2,true);
    pill_btn(boot_skip+1,"B","SKIP",C_PINK,C_PINK_LO,C_PINK_PRESS,keys&4,true);
    mark_dirty(0, 320);
    return;
  }
  if (front_mode(mode)) {
    picking=g->picker!=0 && !g->slot_confirm;
    show_delete=g->picker==2 && !g->slot_confirm && g->occupied[g->cursor];
    title_open=g->title_menu;
    home_modal=g->popup_kind!=POPUP_NONE;
    if (mode == HOME && g->intro_ms) {
      ui_alpha_mode=false;
      round_rect(0,0,320,240,0,C_NAVY);
      text_center(160,100,2,"PROJECT DIVA",C_WHITE);
      text_center(160,142,1,"PRESS START TO SKIP",C_TEAL);
      mark_dirty(0,320);
      cache_kind=CACHE_NONE;
    } else if (mode==ROOM_INSIDE && g->room_asleep) {
      memset(fb,0,320*240*2);
      memset(top,0,400*240*2);
      memset(ui_alpha,255,sizeof ui_alpha);
      mark_dirty(0,320);
      cache_kind=CACHE_NONE;
      scene_epoch++;
      return;
    } else if (mode == ONBOARD && g->lesson) pad(g,keys);
    else draw_menu_bottom(g, mode, keys);
    if (transparent_play && mode != ONBOARD) {
      memset(top, 0, 400 * 240 * 2);
      memset(ui_alpha, 0, sizeof ui_alpha);
      ui_alpha_mode = true;
    } else {
      ui_alpha_mode = false;
      art_play(top);
    }
    art_front(top, g, mode, (unsigned)t);
    return;
  }
  ui_alpha_mode = false;
  if (mode == FAIL) {
    if (cache_kind != CACHE_MENU)
      bake_menu_cache();
    memcpy(fb, bg_cache, sizeof bg_cache);
    menu_header("ERROR", "FAIL", C_CORAL_WARN);
    info_card(C_CORAL_WARN);
    text_center(160, 64, 2, "LOAD ERROR", C_CORAL_WARN);
    text_center(160, 94, 1, "PRESS START TO EXIT", C_SLATE);
    mark_dirty(0, 320);
    fb = top;
    width = 400;
    rect(0, 0, 400, 240, BG_DARK);
    text_center(200, 108, 3, "LOAD ERROR", C_WHITE);
    return;
  }
  if (mode == PREPARE) {
    if (cache_kind != CACHE_MENU)
      bake_menu_cache();
    memcpy(fb, bg_cache, sizeof bg_cache);
    menu_header("LOADING", "PREPARE", C_TEAL_HI);
    info_card(C_TEAL);
    round_rect(38, 34, 244, 48, 5, C_NAVY_FRAME);
    art_card(fb);
    text_center(160, 98, 1, "NOW LOADING...", C_NAVY);
    mark_dirty(0, 320);
    fb = top;
    width = 400;
    art_loading(fb);
    static const uint8_t seq[20][9] = {
        {3, 0, 0, 0, 0, 0, 0, 0, 0}, {2, 3, 0, 0, 0, 0, 0, 0, 0},
        {1, 2, 3, 0, 0, 0, 0, 0, 0}, {0, 1, 2, 3, 0, 0, 0, 0, 0},
        {0, 0, 1, 2, 3, 0, 0, 0, 0}, {0, 0, 0, 1, 2, 3, 0, 0, 0},
        {0, 0, 0, 0, 1, 2, 3, 0, 0}, {0, 0, 0, 0, 0, 1, 2, 3, 0},
        {0, 0, 0, 0, 0, 0, 1, 2, 3}, {0, 0, 0, 0, 0, 0, 0, 1, 3},
        {0, 0, 0, 0, 0, 0, 0, 0, 3}, {0, 0, 0, 0, 0, 0, 0, 3, 2},
        {0, 0, 0, 0, 0, 0, 3, 2, 1}, {0, 0, 0, 0, 0, 3, 2, 1, 0},
        {0, 0, 0, 0, 3, 2, 1, 0, 0}, {0, 0, 0, 3, 2, 1, 0, 0, 0},
        {0, 0, 3, 2, 1, 0, 0, 0, 0}, {0, 3, 2, 1, 0, 0, 0, 0, 0},
        {3, 2, 1, 0, 0, 0, 0, 0, 0}, {3, 1, 0, 0, 0, 0, 0, 0, 0}};
    static const int dx[9] = {330, 338, 345, 353, 360, 368, 375, 383, 390};
    int f = (t >= 0 ? t / 50 : 0) % 20;
    for (int i = 0; i < 9; i++)
      art_load_icon(fb, dx[i], 227, seq[f][i]);
    return;
  }
  if (mode == ENDING) {
    memset(bottom, 0, 320 * 240 * 2);
    mark_dirty(0, 320);
    memset(hit_alpha, 0, sizeof hit_alpha);
    if (transparent_play)
      memset(top, 0, 400 * 240 * 2);
    else
      art_play(top);
    return;
  }
  if (mode == RESULT) {
    draw_menu_bottom(g, mode, keys);
    fb = top;
    width = 400;
    if (transparent_play) {
      memset(top, 0, 400 * 240 * 2);
      memset(ui_alpha, 0, sizeof ui_alpha);
      ui_alpha_mode = true;
    } else
      art_play(top);
    art_result(top, g);
    return;
  }
  if (mode == PAUSED)
    draw_menu_bottom(g, mode, keys);
  else
    pad(g, keys);

  fb = top;
  width = 400;
  if (g->watch_mode && mode == PLAY) {
    memset(hit_alpha, 0, sizeof hit_alpha);
    if (transparent_play)
      memset(top, 0, 400 * 240 * 2);
    else
      art_play(top);
    return;
  }
  art_hud_t(top, g, t);
  if (g->from_tutorial && mode == PLAY && g->next < g->chart.count) {
    Note next=g->chart.notes[g->next];
    static const char *const single[]={"X OR UP","A OR RIGHT","B OR DOWN","Y OR LEFT"};
    static const char *const dual[]={"X + UP","A + RIGHT","B + DOWN","Y + LEFT"};
    char help[48];
    snprintf(help,sizeof help,"%s %s",next.release?"RELEASE":next.kind>=8?"HOLD":"PRESS",
             (next.kind>=4 && next.kind<8 ? dual : single)[next.kind%4]);
    round_rect(118,22,164,16,4,C_NAVY);
    text_center(200,26,1,help,C_WHITE);
  }
  /* Hit burst effects behind active notes */
  for (unsigned fi = 0; fi < 8; fi++) {
    HitFx fx = g->fx[fi];
    int dt = t - fx.when;
    if (fx.when <= 0 || dt < 0 || dt >= 450000 || fx.grade > 2)
      continue;
    art_burst(fb, fx.x, fx.y, dt);
  }
  unsigned end = g->next;
  while (end < g->chart.count && g->chart.notes[end].spawn <= t)
    end++;
  /* Keep actively held hold-release note visible across release.spawn > start.hit gap */
  unsigned draw_end = end;
  if (draw_end == g->next && g->next < g->chart.count) {
    Note hn = g->chart.notes[g->next];
    if (hn.release && (g->held & (1u << (hn.kind % 4))) && t < hn.spawn)
      draw_end = g->next + 1;
  }
  unsigned scroll_px = t > 0 ? (unsigned)(t / 8000) : 0u;
  /* Hold ribbons behind targets & flying notes */
  for (unsigned i = g->next; i < draw_end; i++) {
    Note n = g->chart.notes[i];
    if (n.kind < 8)
      continue;
    float u = t >= n.hit     ? 0.f
              : t <= n.spawn ? 1.f
                             : (float)(n.hit - t) / (float)(n.hit - n.spawn);
    if (n.release && (g->held & (1u << (n.kind % 4)))) {
      art_hold_ribbon(fb, n, 0.f, u, n.kind % 4, scroll_px);
    } else if (!n.release) {
      for (unsigned j = i + 1; j < g->chart.count; j++) {
        Note m = g->chart.notes[j];
        if (m.kind == n.kind && m.release && m.hit > n.hit) {
          float ur = t >= m.hit     ? 0.f
                     : t <= m.spawn ? 1.f
                                    : (float)(m.hit - t) / (float)(m.hit - m.spawn);
          art_hold_ribbon(fb, n, u, ur, n.kind % 4, scroll_px);
          break;
        }
      }
    }
  }
  unsigned cur_idx = draw_end;
  while (cur_idx > g->next) {
    Note n = g->chart.notes[--cur_idx];
    int k = n.kind % 4;
    float u = t >= n.hit     ? 0.f
              : t <= n.spawn ? 1.f
                             : (float)(n.hit - t) / (float)(n.hit - n.spawn);
    float angle = n.angle * 0.017453293f;
    float along = n.distance * .001f * u;
    float side = n.amplitude * .05f * sinf(3.14159265f * n.cycles * u);
    int x = n.x, y = n.y;
    int fx =
        x + lroundf((sinf(angle) * along + cosf(angle) * side) * (400.f / 480));
    int fy = y + lroundf((-cosf(angle) * along + sinf(angle) * side) *
                         (240.f / 272));
    bool hide_rel_tgt = (n.release && cur_idx != g->next);
    if (!hide_rel_tgt) {
      art_target_intro(fb,x,y,t-n.spawn);
      if (n.kind >= 4 && n.kind < 8)
        art_target_fx(fb, x, y, n.kind, u, g->save.psp_notes);
      art_note_target(fb, x, y, k, n.kind, g->save.psp_notes);
      if (n.kind < 4 || n.kind >= 8)
        art_target_fx(fb, x, y, n.kind, u, g->save.psp_notes);
    }
    if (t >= n.spawn)
      art_note_fly(fb, fx, fy, n.kind, g->save.psp_notes);
  }
  if (g->last >= 0 && t >= g->when && t-g->when<650000) {
    HitFx last = g->fx[(g->fx_head - 1u) & 7u];
    art_judge_timed(fb,(unsigned)g->last,g->combo,last.x,last.y,t-g->when);
  }
  if (mode == PAUSED)
    art_pause(top, g);
}

bool front_mode(int mode) {
  return mode == RHYTHM || mode == TITLE || mode == HOME || mode == MENU ||
         mode == MENU_DIFF || mode == ONBOARD || mode == CONFIRM ||
         mode == PV_START || mode == MODULE || mode == MODULE_LIST ||
         mode == HELP_SELECT || mode == OPTIONS || mode == RECORDS ||
         mode == RECORDS_SUB || mode == ROOM_INSIDE || mode == EDIT_SELECT ||
         (mode >= ROOM && mode <= NOTES);
}

int room_songs(const Game *g, int out[37]) {
  int n = 0;
  for (int i=0; i<g->songs; i++)
    if (g->pv[i]==97) { out[n++]=i; break; }
  return n+career_list(g,out+n);
}
static void room_start(Game *g, int song) {
  g->room_track=song;
  g->room_play=true;
  g->room_paused=false;
  g->transport=4;
  g->room_sub=MUSIC_PLAYER;
}
static void room_skip(Game *g,int dir) {
  int list[37];
  int n=room_songs(g,list);
  if (g->room_queue && g->queue_count) {
    g->queue_pos=(g->queue_pos+dir+g->queue_count)%g->queue_count;
    room_start(g,g->queue[g->queue_pos]);
  } else if (n) {
    g->room_juke_sel=(g->room_juke_sel+dir+n)%n;
    room_start(g,list[g->room_juke_sel]);
  }
}
void room_finished(Game *g, bool failed) {
  g->room_paused=false;
  if (!failed && g->room_queue && g->queue_pos+1<g->queue_count) {
    g->room_track=g->queue[++g->queue_pos];
  } else if (!failed && g->room_repeat) {
    if (g->room_queue && g->queue_count) g->room_track=g->queue[g->queue_pos=0];
  } else g->room_play=false;
}
int front_input(Game *g, int mode, unsigned down, bool start, bool back,
                bool toggle) {
  bool fold_btn = !(mode == NOTES && g->popup_kind == POPUP_NONE);
  bool ok = fold_btn ? (start || (down & 2)) : false;
  if (fold_btn)
    back |= (down & 4) != 0;

  if (mode==ROOM_INSIDE && (g->room_asleep || g->timer_ring)) {
    if (down || start || back || toggle) {
      g->room_asleep=g->timer_ring=false;
    }
    return ROOM_INSIDE;
  }
  /* Universal modal popup handler (POPUP_*) */
  if (g->popup_kind != POPUP_NONE) {
    int pk = g->popup_kind;
    if (pk == POPUP_SHOP_NEW || pk == POPUP_HOME_SAVE_OK ||
        pk == POPUP_HOME_SAVE_FAIL || pk == POPUP_OPT_AUTOSAVE_ON ||
        pk == POPUP_OPT_NO_SYS || pk == POPUP_OPT_INSTALL_MISS ||
        pk == POPUP_ADHOC_NA || pk == POPUP_DEFAULT_CHAR ||
        pk == POPUP_ROOM_GIFT_OK ||
        pk == POPUP_DATA_DONE) {
      if (ok || back) {
        int ret = g->popup_ret_mode;
        g->popup_kind = POPUP_NONE;
        if (pk == POPUP_OPT_AUTOSAVE_ON || pk == POPUP_OPT_NO_SYS ||
            pk == POPUP_OPT_INSTALL_MISS)
          return ret ? ret : HOME;
        return mode;
      }
      return mode;
    }
    if (back) {
      g->popup_kind = POPUP_NONE;
      if (pk == POPUP_EDIT_SAVE_EXIT) {
        g->edit_dirty = false;
        g->edit_active = false;
        g->edit_exit_after_save = false;
        g->edit_playing = false;
        return EDIT_SELECT;
      }
      return mode;
    }
    if (ok) {
      int arg = g->popup_arg;
      g->popup_kind = POPUP_NONE;
      if (pk == POPUP_SHOP_EXIT || pk == POPUP_REC_EXIT ||
          pk == POPUP_ROOM_EXIT) {
        g->room_play = false;
        g->room_view_only = false;
        return HOME;
      }
      if (pk == POPUP_HOME_TITLE) {
        g->title_menu = false;
        g->title_sel = 0;
        g->home_sel = 0;
        return TITLE;
      }
      if (pk == POPUP_SAVE_CONFIRM) {
        g->manual_save = 2;
        return HOME;
      }
      if (pk == POPUP_HOME_GO) {
        if (arg == 3) {
          g->shop_stage = 0;
          g->shop_cat = 0;
          g->shop_tab = 0;
          g->shop_sel = 0;
          g->shop_sub = 0;
          if (g->save.new_shop_flag) {
            g->save.new_shop_flag = 0;
            g->popup_kind = POPUP_SHOP_NEW;
          }
          return SHOP;
        }
        if (arg == 4) {
          g->rec_sel = 0;
          return RECORDS;
        }
        if (arg == 6) {
          g->adhoc_sel = 0;
          return LINK_MENU;
        }
      }
      if (pk==POPUP_ROOM_TIMER) {
        g->room_sub=TIMER_SETUP;
        g->timer_field=0;
        g->timer_value=g->room_menu_sel==7 ?
          (g->save.wake_minute_plus_one ? g->save.wake_minute_plus_one-1 : 0) :
          (g->room_menu_sel==5 && g->save.sleep_minutes ? g->save.sleep_minutes : 5);
        return ROOM_INSIDE;
      }
      if (pk == POPUP_MUSIC_ENTER) {
        g->music_menu=0;
        g->room_sub=MUSIC_MENU;
        return ROOM_INSIDE;
      }
      if (pk == POPUP_MUSIC_DELETE) {
        g->queue_count=g->queue_pos=0;
        if (g->room_queue) g->room_play=g->room_paused=g->room_queue=false;
        return ROOM_INSIDE;
      }
      if (pk == POPUP_ROOM_ENTER) {
        g->save.active_room = (uint8_t)g->room_sel;
        g->room_menu_sel = 0;
        g->room_sub = 0;
        g->room_play = false;
        g->room_paused=g->room_repeat=g->room_queue=false;
        g->room_view_only = true;
        g->room_juke_sel = g->room_track = 0;
        return ROOM_INSIDE;
      }
      if (pk == POPUP_OPT_IMPORT || pk == POPUP_OPT_TRANSFER) {
        g->popup_kind = POPUP_ADHOC_NA;
        return OPTIONS;
      }
      if (pk == POPUP_EDIT_GO) {
        g->edit_mode_choice = (uint8_t)(arg >= 0 && arg < 3 ? arg : 0);
        g->edit_msg[0] = '\0';
        return EDIT_SELECT;
      }
      if (pk == POPUP_EDIT_SAVE_EXIT) {
        g->edit_save_req = true;
        g->edit_exit_after_save = true;
        g->edit_playing = false;
        return NOTES;
      }
    }
    return mode;
  }

  if (mode == ONBOARD) {
    if (g->picker) {
      if (g->slot_confirm) {
        if (back) { g->slot_confirm=false; return ONBOARD; }
        if (!(down&2)) return ONBOARD;
        int i=g->cursor;
        if (g->picker==1) {
          if (profile_select(g,true)) return ONBOARD;
          g->onboard_msg=5;
        } else {
          bool deleted=save_delete_slot(profile_path(i));
          profile_scan(g);
          if (deleted && !g->occupied[i]) {
            if (i==g->profile) {
              unsigned lang=g->save.lang, notes=g->save.psp_notes;
              save_init(&g->save);
              g->save.lang=lang;
              g->save.psp_notes=notes;
              g->has_save=false;
            }
            g->onboard_msg=2;
          } else g->onboard_msg=5;
        }
        g->slot_confirm=false;
        return ONBOARD;
      }
      if (back) { g->picker=0; return TITLE; }
      if (down & (16|128)) g->cursor=(g->cursor+2)%3;
      if (down & (64|32)) g->cursor=(g->cursor+1)%3;
      if ((g->picker==2 && (down&1)) || (g->picker==1 && ok && g->occupied[g->cursor])) {
        g->slot_confirm=g->occupied[g->cursor];
        g->onboard_msg=g->slot_confirm ? 0 : 4;
      } else if (ok) {
        bool fresh=g->picker==1;
        if (profile_select(g,fresh)) return fresh ? ONBOARD : HOME;
        g->onboard_msg=4;
      } else if (down) g->onboard_msg=0;
      return ONBOARD;
    }
    if (g->lesson) {
      if (start || (down & UI_KEY_START)) { g->lesson=0; return RHYTHM; }
      unsigned k=g->practice_keys;
      int l=g->lesson;
      if (l==11) {
        if (back || ok) { g->lesson=0; return ok ? CONFIRM : RHYTHM; }
      } else if (l<=8) {
        if (down & (1u<<(l-1))) ++g->lesson;
      } else if (l==9) {
        if ((k & 34)==34 && (down & 34)) ++g->lesson;
      } else if (g->practice_hold) {
        if (!(k & 68)) {
          if (g->practice_ms>=600) ++g->lesson;
          g->practice_hold=false;
        }
      } else if (down & 68) {
        g->practice_ms=0;
        g->practice_hold=true;
      }
      return ONBOARD;
    }
    int st = g->onboard_step;
    if (down || start || back)
      g->onboard_msg = 0;
    if (st >= 0 && st <= 2) {
      if (ok)
        g->onboard_step = st + 1;
    } else if (st == 3) {
      if (ok) {
        g->onboard_step = 4;
        g->onboard_action = 3;
      } else if (back)
        g->onboard_step = 5;
    } else if (st == 4) {
      if (ok)
        g->onboard_step = 6;
    } else if (st == 5) {
      if (ok)
        g->onboard_step = 6;
      else if (back)
        g->onboard_step = 3;
    } else if (st == 6) {
      if (ok) {
        g->onboard_step = 7;
        g->onboard_action = 3;
      } else if (back)
        g->onboard_step = 8;
    } else if (st == 7) {
      if (ok)
        g->onboard_step = 8;
    } else if (st == 8) {
      if (ok) {
        g->save.autosave = 1;
        g->onboard_step = 9;
      } else if (back)
        g->onboard_step = 10;
    } else if (st == 9) {
      if (ok) {
        g->save.autosave = 1;
        g->onboard_action = 1; /* Save and enter HOME */
      } else if (back)
        g->onboard_step = 8;
    } else if (st == 10) {
      if (ok) {
        g->save.autosave = 0;
        g->onboard_step = 0;
        g->onboard_action = 0;
        return HOME;
      } else if (back)
        g->onboard_step = 9;
    }
    return ONBOARD;
  }

  if (mode == TITLE) {
    if (!g->title_menu) {
      if (ok)
        g->title_menu = true;
      return TITLE;
    }
    if (back) {
      g->title_menu = false;
      return TITLE;
    }
    if (down & 16 && g->title_sel > 0)
      g->title_sel--;
    if (down & 64 && g->title_sel < 2)
      g->title_sel++;
    if (g->title_sel == 2)
      return ok ? DATA_INFO : TITLE;
    if (ok && !g->test_catalog) {
      profile_scan(g);
      g->slot_confirm=false;
      g->picker=g->title_sel==0 ? 1 : 2;
      g->cursor=g->profile;
      for (int i=0;i<3;i++)
        if (g->picker==1 ? !g->occupied[i] : g->valid_slot[i]) { g->cursor=i; break; }
      g->onboard_msg=0;
      return ONBOARD;
    }
    return ok ? HOME : TITLE;
  }

  if (mode == HOME) {
    if (ok || down)
      g->manual_save = 0;
    if ((down & 16) && g->home_sel > 0)
      g->home_sel--;
    if ((down & 64) && g->home_sel < HOME_COUNT - 1)
      g->home_sel++;
    if (!ok)
      return HOME;
    if (g->home_sel == HOME_SAVE) {
      if (g->test_catalog) {
        g->manual_save = 2;
        return HOME;
      }
      g->popup_kind = POPUP_SAVE_CONFIRM;
      return HOME;
    }
    if (g->home_sel == HOME_TITLE) {
      if (g->test_catalog) {
        g->title_menu = false;
        g->title_sel = 0;
        g->home_sel = 0;
        return TITLE;
      }
      g->popup_kind = POPUP_HOME_TITLE;
      return HOME;
    }
    if (!g->test_catalog &&
        (g->home_sel == 3 || g->home_sel == 4 || g->home_sel == 6)) {
      g->popup_kind = POPUP_HOME_GO;
      g->popup_arg = g->home_sel;
      return HOME;
    }
    static const int dest[] = {RHYTHM,  MODULE, ROOM,      SHOP,
                               RECORDS, EDIT,   LINK_MENU, OPTIONS};
    g->saved_module = g->mod_sel;
    g->return_from_module = 0;
    g->room_play = false;
    g->room_sel = g->save.active_room % 9;
    g->rhythm_sel = 1;
    g->option_sel = 0;
    g->opt_autosave_entry = g->save.autosave;
    g->rec_sel = 0;
    g->edit_sel = 0;
    g->adhoc_sel = 0;
    g->char_sel = 0;
    g->shop_stage = 0;
    g->shop_cat = 0;
    g->shop_tab = 0;
    g->shop_sel = 0;
    g->shop_sub = 0;
    g->from_tutorial = false;
    return dest[g->home_sel];
  }

  if (mode == RHYTHM) {
    if (back)
      return HOME;
    g->rhythm_sel = (g->rhythm_sel + 3 + !!(down & 64) - !!(down & 16)) % 3;
    if (ok && g->rhythm_sel == 2)
      return EXTRA;
    if (ok && g->rhythm_sel == 1) {
      g->from_tutorial = false;
      g->watch_mode = false;
      g->sel = career_step(g, 0);
      return MENU;
    }
    if (ok && !g->rhythm_sel) {
      for (int i = 0; i < g->songs; i++)
        if (g->pv[i] == 97) {
          g->sel = i;
          g->diff = 0; /* Tutorial starts on EASY */
          g->confirm_sel = 0;
          g->from_tutorial = true;
          g->watch_mode = false;
          if (!g->test_catalog) {
            g->lesson=1;
            g->practice_hold=false;
            return ONBOARD;
          }
          return CONFIRM;
        }
    }
    return RHYTHM;
  }

  if (mode == CONFIRM) {
    int ret = g->edit_active   ? g->edit_return_mode
              : g->from_tutorial ? RHYTHM
              : g->watch_mode    ? MENU
                                 : MENU_DIFF;
    if (back) {
      g->watch_mode = false;
      if (g->edit_active && ret == EDIT_SELECT)
        g->edit_active = false;
      return ret;
    }
    if (ok)
      return PREPARE;
    return CONFIRM;
  }

  if (mode == MENU) {
    if (back) {
      g->locked_row=0;
      return RHYTHM;
    }
    if (down & (16|64)) {
      int rows[36], count=career_rows(g,rows);
      int pos=g->locked_row-1;
      if (pos<0)
        for(int i=0;i<count;i++) if(rows[i]==g->sel) { pos=i; break; }
      int to=pos+!!(down&64)-!!(down&16);
      if(to>=0 && to<count) {
        if(rows[to]<0) g->locked_row=to+1;
        else { g->sel=rows[to]; g->locked_row=0; }
      }
      return MENU;
    }
    if (g->locked_row) return MENU;
    if (start) {
      g->save.default_char_flag = !g->save.default_char_flag;
      g->mod_sel = 0;
      if (g->save.default_char_flag && !g->test_catalog)
        g->popup_kind = POPUP_DEFAULT_CHAR;
      return MENU;
    }
    if (down & 256) {
      g->help_list_sel = g->help_equipped > 0 ? g->help_equipped - 1 : 0;
      g->return_from_module = MENU;
      return HELP_SELECT;
    }
    if (down & 512) {
      g->saved_module = g->mod_sel;
      g->return_from_module = MENU;
      g->char_sel = (g->mod_sel > 0 && g->mod_sel <= g->module_count &&
                     g->mod_sel <= 192)
                        ? (int)module_char_id(g->modules[g->mod_sel - 1])
                        : 0;
      return MODULE;
    }
    if (down & 8) {
      g->preview_muted = !g->preview_muted;
      return MENU;
    }
    if (down & 1) {
      g->watch_mode = true;
      g->from_tutorial = false;
      g->confirm_sel = 0;
      return CONFIRM;
    }

    if (down & 2) {
      g->from_tutorial = false;
      g->watch_mode = false;
      g->diff = g->save.last_diff & 3;
      if (!diff_unlocked(g, g->sel, g->diff)) {
        g->diff = 1;
        if (!diff_unlocked(g, g->sel, g->diff))
          g->diff = 0;
      }
      return MENU_DIFF;
    }
    if (toggle)
      adjust_options(g, false, false, true);
    return MENU;
  }

  if (mode == MENU_DIFF) {
    if (back)
      return MENU;
    if (down & 32) {
      for (int d = g->diff + 1; d < 4; d++)
        if (diff_unlocked(g, g->sel, d)) {
          g->diff = d;
          g->save.last_diff = (uint8_t)d;
          break;
        }
    } else if (down & 128) {
      for (int d = g->diff - 1; d >= 0; d--)
        if (diff_unlocked(g, g->sel, d)) {
          g->diff = d;
          g->save.last_diff = (uint8_t)d;
          break;
        }
    }
    if (down & 2) {
      g->from_tutorial = false;
      g->watch_mode = false;
      g->save.last_diff = (uint8_t)(g->diff & 3);
      g->confirm_sel = 0;
      return CONFIRM;
    }
    if (toggle)
      adjust_options(g, false, false, true);
    return MENU_DIFF;
  }

  if (mode == HELP_SELECT) {
    if (back) {
      int ret = g->return_from_module ? g->return_from_module : MENU;
      g->return_from_module = 0;
      return ret;
    }
    if ((down & 16) && g->help_list_sel > 0)
      g->help_list_sel--;
    if ((down & 64) && g->help_list_sel < 4)
      g->help_list_sel++;
    if (ok) {
      int hi = g->help_list_sel;
      if (g->save.help_stock[hi] > 0) {
        g->help_equipped = (g->help_equipped == hi + 1) ? 0 : (hi + 1);
      } else {
        g->shop_sfx = 3;
      }
    }
    return HELP_SELECT;
  }

  if (mode == PV_START) {
    if (g->pv_rank_overlay) {
      if (back || ok || (down & (1 | 8)))
        g->pv_rank_overlay = false;
      return PV_START;
    }
    if (back) {
      int ret = g->edit_active   ? g->edit_return_mode
                : g->from_tutorial ? RHYTHM
                : g->watch_mode    ? MENU
                                   : MENU_DIFF;
      if (g->edit_active && ret == EDIT_SELECT) {
        g->edit_active = false;
        g->watch_mode = false;
      }
      return ret;
    }
    if ((down & 8) && g->pv[g->sel] != 97 && !g->watch_mode) {
      g->pv_rank_overlay = true;
      return PV_START;
    }
    if (down & (32 | 1))
      g->hit_se = (g->hit_se + 1) % 10;
    else if (down & 128)
      g->hit_se = (g->hit_se + 9) % 10;
    return ok ? LOADING : PV_START;
  }

  if (mode == SHOP) {
    if (g->shop_stage == 0) {
      if (back) {
        if (g->test_catalog)
          return HOME;
        g->popup_kind = POPUP_SHOP_EXIT;
        return SHOP;
      }
      if ((down & 16) && g->shop_cat > 0)
        g->shop_cat--;
      if ((down & 64) && g->shop_cat < SHOP_CATS - 1)
        g->shop_cat++;
      if (ok) {
        g->shop_stage = 1;
        g->shop_tab = 0;
        g->shop_sel = 0;
        g->shop_sub = 0;
      }
      return SHOP;
    }
    int cat = g->shop_cat & 3;
    int sc_cnt = (int)shop_cat_sc_cnt[cat];
    int sc = (int)shop_cat_sc_start[cat] + (g->shop_tab % sc_cnt);
    int n = shop_sc_count(sc);
    if (g->shop_sub == 1 || g->shop_sub == 3) {
      if (ok || back)
        g->shop_sub = 0;
      return SHOP;
    }
    if (g->shop_sub == 2) {
      if (back) {
        g->shop_sub = 0;
        return SHOP;
      }
      if (ok && n > 0) {
        int id = shop_sc_item_id(sc, g->shop_sel);
        int price = shop_item_price(sc, id);
        if ((int)g->save.total_dp >= price && save_shop_grant(&g->save, sc, id)) {
          g->save.total_dp -= (uint32_t)price;
          g->shop_sfx = 1; /* SFX_BUY */
        } else {
          g->shop_sfx = 2; /* SFX_NO_BUY */
        }
        g->shop_sub = 0;
      }
      return SHOP;
    }
    if (back) {
      g->shop_stage = 0;
      return SHOP;
    }
    if (sc_cnt > 1 && (down & (256 | 512 | 32 | 128))) {
      int dir = (down & (512 | 32)) ? 1 : -1;
      g->shop_tab = (g->shop_tab + sc_cnt + dir) % sc_cnt;
      g->shop_sel = 0;
      return SHOP;
    }
    if ((down & 16) && g->shop_sel > 0)
      g->shop_sel--;
    if ((down & 64) && g->shop_sel + 1 < n)
      g->shop_sel++;
    if (ok && n > 0) {
      int id = shop_sc_item_id(sc, g->shop_sel);
      if (!save_shop_item_unlocked(&g->save, sc, id)) {
        g->shop_sfx = 3; /* locked */
      } else if (save_shop_item_stock(&g->save, sc, id) >=
                 save_shop_item_max(sc)) {
        g->shop_sub = 3; /* Max owned */
        g->shop_msg_ms = 0;
        g->shop_sfx = 2;
      } else if ((int)g->save.total_dp < shop_item_price(sc, id)) {
        g->shop_sub = 1; /* Insufficient DP */
        g->shop_msg_ms = 0;
        g->shop_sfx = 2;
      } else {
        g->shop_sub = 2; /* Buy confirm */
      }
    }
    return SHOP;
  }

  if (mode == MODULE) {
    if (back) {
      int ret = g->return_from_module ? g->return_from_module : HOME;
      g->mod_sel = g->saved_module;
      g->return_from_module = 0;
      return ret;
    }
    if ((down & 16) && g->char_sel > 0)
      g->char_sel--;
    if ((down & 64) && g->char_sel < SHOP_CHARS - 1)
      g->char_sel++;
    if (ok) {
      int ch = g->char_sel >= 0 && g->char_sel < SHOP_CHARS ? g->char_sel : 0;
      int cnt = shop_char_cnt[ch];
      int cur = g->save.char_mod[ch];
      if (cur < 0)
        cur = 0;
      if (cur >= cnt)
        cur = cnt - 1;
      g->mod_list_sel = cur;
      return MODULE_LIST;
    }
    return MODULE;
  }

  if (mode == MODULE_LIST) {
    int ch = g->char_sel >= 0 && g->char_sel < SHOP_CHARS ? g->char_sel : 0;
    int st = shop_char_start[ch], cnt = shop_char_cnt[ch];
    if (back)
      return MODULE;
    if ((down & 16) && g->mod_list_sel > 0)
      g->mod_list_sel--;
    if ((down & 64) && g->mod_list_sel + 1 < cnt)
      g->mod_list_sel++;
    if (down & (256 | 512)) {
      int nch = (ch + SHOP_CHARS + ((down & 512) ? 1 : -1)) % SHOP_CHARS;
      g->char_sel = nch;
      int ncnt = shop_char_cnt[nch];
      int ncur = g->save.char_mod[nch];
      if (ncur >= ncnt)
        ncur = 0;
      g->mod_list_sel = ncur;
      int nmid = shop_char_start[nch] + ncur;
      if (save_bit_get(g->save.mod_owned, nmid)) {
        game_apply_module_id(g, nmid);
        save_bit_set(g->save.mod_new, nmid, false);
      }
      return MODULE_LIST;
    }
    int mid = st + g->mod_list_sel;
    if ((down & (16 | 64)) && save_bit_get(g->save.mod_owned, mid)) {
      game_apply_module_id(g, mid);
      save_bit_set(g->save.mod_new, mid, false);
    }
    if (ok) {
      if (save_bit_get(g->save.mod_owned, mid) && mid < g->module_count) {
        int ret = g->return_from_module ? g->return_from_module : HOME;
        game_apply_module_id(g, mid);
        save_bit_set(g->save.mod_new, mid, false);
        g->save.char_mod[ch] = (uint8_t)g->mod_list_sel;
        g->save.default_char_flag = 0u;
        g->return_from_module = 0;
        return ret;
      }
      g->shop_sfx = 3;
    }
    return MODULE_LIST;
  }

  if (mode == ROOM) {
    if (back)
      return HOME;
    if ((down & 16) && g->room_sel > 0)
      g->room_sel--;
    if ((down & 64) && g->room_sel < SHOP_ROOMS - 1)
      g->room_sel++;
    if (ok) {
      if (g->save.room_owned & (1u << g->room_sel)) {
        g->popup_kind = POPUP_ROOM_ENTER;
      } else {
        g->shop_sfx = 3;
      }
    }
    return ROOM;
  }

  if (mode == ROOM_INSIDE) {
    if (g->room_sub==TIMER_SETUP) {
      int which=g->room_menu_sel;
      int step=(down&16)?1:(down&64)?-1:0;
      if (back) {g->room_sub=0;return ROOM_INSIDE;}
      if (down&1) {
        if (which==5) {g->room_sleep_at=0;g->save.sleep_minutes=0;}
        if (which==6) g->room_alarm_at=0;
        if (which==7) {g->room_wake_at=0;g->save.wake_minute_plus_one=0;}
        g->timer_save=which!=6;
        g->room_sub=0;
        return ROOM_INSIDE;
      }
      if (which==7) {
        if (down&(32|128|256|512)) g->timer_field^=1;
        int h=g->timer_value/60,m=g->timer_value%60;
        if (g->timer_field) m=(m+step+60)%60;
        else h=(h+step+24)%24;
        g->timer_value=h*60+m;
      } else {
        g->timer_value+=5*step;
        if (g->timer_value<5) g->timer_value=5;
        if (g->timer_value>60) g->timer_value=60;
      }
      if (ok) {
        if (which==7) {
          g->room_juke_sel=0;
          g->room_sub=WAKE_LIST;
        } else {
          int64_t end=g->room_now+60*g->timer_value;
          if (which==5) {
            g->room_sleep_at=end;
            g->save.sleep_minutes=g->timer_value;
            g->timer_save=true;
          } else g->room_alarm_at=end;
          g->room_sub=0;
          g->room_view_only=true;
        }
      }
      return ROOM_INSIDE;
    }
    if (g->room_sub==WAKE_LIST) {
      int list[37], n=room_songs(g,list);
      if (back) g->room_sub=TIMER_SETUP;
      else if (n) {
        int pos=g->room_juke_sel+(down&256?-6:down&512?6:down&16?-1:down&64?1:0);
        g->room_juke_sel=pos<0?0:pos>=n?n-1:pos;
        if (ok) {
          g->save.wake_minute_plus_one=g->timer_value+1;
          g->save.wake_song=list[g->room_juke_sel];
          g->room_wake_at=0;
          g->timer_save=true;
          g->room_sub=0;
          g->room_view_only=true;
        }
      }
      return ROOM_INSIDE;
    }
    if ((down & 1) || toggle) {
      g->room_view_only = !g->room_view_only;
      return ROOM_INSIDE;
    }
    if (g->room_view_only) {
      if (ok)
        g->room_view_only = false;
      else if (back)
        g->popup_kind = POPUP_ROOM_EXIT;
      return ROOM_INSIDE;
    }
    if (g->room_sub == 0) {
      if (back) {
        g->popup_kind = POPUP_ROOM_EXIT;
        return ROOM_INSIDE;
      }
      if ((down & (16|256)) && g->room_menu_sel > 0)
        g->room_menu_sel--;
      if ((down & (64|512)) && g->room_menu_sel < 7)
        g->room_menu_sel++;
      if (ok) {
        if (g->room_menu_sel == 0) {
          g->room_theme_sel = g->save.room_theme[g->room_sel % 9];
          g->room_sub = 1;
        } else if (g->room_menu_sel == 1) {
          g->room_item_cat = 0;
          g->room_item_sel = 0;
          g->room_sub = 2;
        } else if (g->room_menu_sel == 2) {
          g->popup_kind = POPUP_MUSIC_ENTER;
        } else if (g->room_menu_sel == 3) {
          int list[36], n=career_list(g,list);
          if (!n) return ROOM_INSIDE;
          g->sel=list[0];
          g->locked_row=0;
          g->room_sub = 4;
        } else if (g->room_menu_sel == 4) {
          g->room_sub = 5;
        } else {
          g->popup_kind = POPUP_ROOM_TIMER;
        }
      }
      return ROOM_INSIDE;
    }
    if (g->room_sub==MUSIC_MENU) {
      if (back) g->room_sub=0;
      else if ((down & (16|256)) && g->music_menu>0) g->music_menu--;
      else if ((down & (64|512)) && g->music_menu<4) g->music_menu++;
      else if (ok) {
        switch (g->music_menu) {
        case 0: g->room_juke_sel=0; g->room_sub=MUSIC_LIST; break;
        case 1:
          if (g->queue_count) {
            g->room_queue=true;
            g->queue_pos=0;
            room_start(g,g->queue[0]);
          } else g->shop_sfx=3;
          break;
        case 2: g->room_juke_sel=0; g->room_sub=MUSIC_EDIT; break;
        case 3: if (g->queue_count) g->popup_kind=POPUP_MUSIC_DELETE;
                else g->shop_sfx=3;
                break;
        case 4: g->room_sub=0; break;
        }
      }
      return ROOM_INSIDE;
    }
    if (g->room_sub==MUSIC_LIST || g->room_sub==MUSIC_EDIT) {
      int list[37], n=room_songs(g,list);
      int *pos=&g->room_juke_sel;
      if (back) g->room_sub=MUSIC_MENU;
      else if (n>0) {
        *pos += down & 256 ? -6 : down & 512 ? 6 : down & 16 ? -1 : down & 64 ? 1 : 0;
        if (*pos<0) *pos=0;
        if (*pos>=n) *pos=n-1;
        if (ok && g->room_sub==MUSIC_LIST) {
          g->room_queue=false;
          room_start(g,list[*pos]);
        } else if (ok) {
          int i=0;
          while (i<g->queue_count && g->queue[i]!=list[*pos]) ++i;
          if (g->room_queue) g->room_play=g->room_paused=g->room_queue=false;
          if (i<g->queue_count) {
            --g->queue_count;
            for (;i<g->queue_count;i++) g->queue[i]=g->queue[i+1];
          } else if (i<37) g->queue[g->queue_count++]=list[*pos];
        }
      }
      return ROOM_INSIDE;
    }
    if (g->room_sub==MUSIC_PLAYER && back) {
      g->room_sub=g->room_queue ? MUSIC_MENU : MUSIC_LIST;
      return ROOM_INSIDE;
    }
    if (back) {
      g->room_sub = 0;
      return ROOM_INSIDE;
    }
    if (g->room_sub == 1) {
      if ((down & (16|256)) && g->room_theme_sel > 0)
        g->room_theme_sel--;
      if ((down & (64|512)) && g->room_theme_sel < SHOP_THEMES - 1)
        g->room_theme_sel++;
      if (ok) {
        if (g->save.theme_owned & (1u << g->room_theme_sel))
          g->save.room_theme[g->room_sel % 9] = (uint8_t)g->room_theme_sel;
        else
          g->shop_sfx = 3;
      }
    } else if (g->room_sub == 2) {
      int cnt = g->room_item_cat == 0   ? SHOP_FLOOR
                : g->room_item_cat == 1 ? SHOP_SHELF
                                        : SHOP_WALL;
      if (down & (256 | 512)) {
        g->room_item_cat = (g->room_item_cat + 3 + ((down & 512) ? 1 : -1)) % 3;
        g->room_item_sel = 0;
      }
      if ((down & 16) && g->room_item_sel > 0)
        g->room_item_sel--;
      if ((down & 64) && g->room_item_sel + 1 < cnt)
        g->room_item_sel++;
      if (ok) {
        if (save_shop_item_stock(&g->save, g->room_item_cat, g->room_item_sel) > 0)
          g->popup_kind = POPUP_ROOM_GIFT_OK;
        else
          g->shop_sfx = 3;
      }
    } else if (g->room_sub == MUSIC_PLAYER) {
      if (down & (128|32)) g->transport=(g->transport+(down&128?5:1))%6;
      int command=down&256?1:down&512?5:down&8?2:ok?g->transport:-1;
      switch (command) {
      case 0: g->room_repeat=!g->room_repeat; break;
      case 1: case 5: room_skip(g,command==1?-1:1); break;
      case 2: g->room_play=g->room_paused=false; break;
      case 3: if (g->room_play) g->room_paused=!g->room_paused; break;
      case 4: room_start(g,g->room_track); break;
      }
    } else if (g->room_sub == 4) {
      select_song(g, down & 256 ? 16 : down & 512 ? 64 : down & 80);
      if (ok) {
        g->watch_mode = true;
        g->from_tutorial = false;
        return CONFIRM;
      }
    } else if (g->room_sub == 5) {
      if (down & (16 | 128 | 256))
        g->visual_sel = (g->visual_sel + 31) % 32;
      if (down & (64 | 32 | 512))
        g->visual_sel = (g->visual_sel + 1) % 32;
    }
    return ROOM_INSIDE;
  }

  if (mode == RECORDS) {
    if (back) {
      if (g->test_catalog)
        return HOME;
      g->popup_kind = POPUP_REC_EXIT;
      return RECORDS;
    }
    if ((down & 16) && g->rec_sel > 0)
      g->rec_sel--;
    if ((down & 64) && g->rec_sel < 6)
      g->rec_sel++;
    if (ok) {
      g->rec_sub = g->rec_sel;
      return RECORDS_SUB;
    }
    return RECORDS;
  }

  if (mode == RECORDS_SUB) {
    if (back)
      return RECORDS;
    if (g->rec_sub == 1) {
      select_song(g, down & 80);
      if (ok)
        return DETAILS;
    }
    return RECORDS_SUB;
  }

  if (mode == DETAILS) {
    if (back || ok)
      return RECORDS_SUB;
    if (down & (256 | 128))
      g->sel = (g->sel + g->songs - 1) % g->songs;
    if (down & (512 | 32))
      g->sel = (g->sel + 1) % g->songs;
    return DETAILS;
  }

  if (mode == EDIT) {
    if (back)
      return HOME;
    if ((down & 16) && g->edit_sel > 0)
      g->edit_sel--;
    if ((down & 64) && g->edit_sel < 2)
      g->edit_sel++;
    if (ok) {
      g->popup_kind = POPUP_EDIT_GO;
      g->popup_arg = g->edit_sel;
    }
    return EDIT;
  }

  if (mode == EDIT_SELECT) {
    if (back) {
      g->edit_active = false;
      return EDIT;
    }
    if (down & (16 | 64)) {
      select_song(g, down & 80);
      g->edit_msg[0] = '\0';
    }
    if (down & (256 | 128))
      g->diff = (g->diff + 3) & 3;
    if (down & (512 | 32))
      g->diff = (g->diff + 1) & 3;
    if ((down & 8) && g->edit_has_custom) {
      g->edit_del_req = true;
      return EDIT_SELECT;
    }
    if (ok) {
      g->edit_active = true;
      g->edit_sub = 0;
      g->edit_msg[0] = '\0';
      if (g->edit_mode_choice == 0) {
        g->edit_return_mode = NOTES;
        return NOTES;
      } else if (g->edit_mode_choice == 1) {
        g->watch_mode = false;
        g->edit_return_mode = EDIT_SELECT;
        return PV_START;
      } else {
        g->watch_mode = true;
        g->edit_return_mode = EDIT_SELECT;
        g->confirm_sel = 0;
        return CONFIRM;
      }
    }
    return EDIT_SELECT;
  }

  if (mode == LINK_MENU) {
    if (back)
      return HOME;
    if ((down & 16) && g->adhoc_sel > 0)
      g->adhoc_sel--;
    if ((down & 64) && g->adhoc_sel < 4)
      g->adhoc_sel++;
    if (ok) {
      if (g->adhoc_sel == 4)
        return HOME;
      g->popup_kind = POPUP_ADHOC_NA;
    }
    return LINK_MENU;
  }

  if (mode == DATA_INFO) {
    if (back)
      return TITLE;
    if (ok)
      g->popup_kind = POPUP_DATA_DONE;
    return DATA_INFO;
  }

  if (mode == EXTRA)
    return ok || back ? RHYTHM : EXTRA;

  if (mode == NOTES) {
    if (start) {
      g->edit_playing = false;
      g->edit_active = true;
      g->watch_mode = false;
      g->edit_return_mode = NOTES;
      return PV_START;
    }
    int bpm = (g->edit_bpm >= 60 && g->edit_bpm <= 300) ? g->edit_bpm : 120;
    int beat_us = 60000000 / bpm;
    int snap_div = g->edit_snap == 0 ? 4 : g->edit_snap == 1 ? 2 : 1;
    int step = beat_us / snap_div;
    if (step < 10000)
      step = 10000;
    if (down)
      g->edit_playing = false;
    if (g->edit_sub == 0) {
      /* Tool 0: TARGET / SCRUB */
      if (back || (down & 4)) {
        if (g->edit_dirty) {
          g->popup_kind = POPUP_EDIT_SAVE_EXIT;
          return NOTES;
        }
        g->edit_active = false;
        return EDIT_SELECT;
      }
      if (down & 128) {
        g->edit_cursor_us -= step;
        if (g->edit_cursor_us < 0)
          g->edit_cursor_us = 0;
        g->note_index = chart_nearest_note(&g->chart, g->edit_cursor_us);
      }
      if (down & 32) {
        g->edit_cursor_us += step;
        if (g->edit_cursor_us > 599500000)
          g->edit_cursor_us = 599500000;
        g->note_index = chart_nearest_note(&g->chart, g->edit_cursor_us);
      }
      if (g->chart.count && (down & (16 | 64))) {
        int n = g->note_index + !!(down & 64) - !!(down & 16);
        if (n < 0)
          n = 0;
        if ((unsigned)n >= g->chart.count)
          n = (int)g->chart.count - 1;
        g->note_index = n;
        int cur = g->chart.notes[n].hit;
        if (cur < 0)
          cur = 0;
        if (cur > 599500000)
          cur = 599500000;
        g->edit_cursor_us = cur;
      }
      if (down & 2) {
        int new_idx = g->note_index;
        if (chart_add_note(&g->chart, g->edit_cursor_us, g->edit_kind, 200, 120,
                           &new_idx)) {
          g->note_index = new_idx;
          g->edit_dirty = true;
          snprintf(g->edit_msg, sizeof g->edit_msg, "NOTE ADDED");
        } else {
          snprintf(g->edit_msg, sizeof g->edit_msg, "CHART FULL");
        }
        g->edit_msg_ms = 1200u;
      }
      if ((down & 1) && g->chart.count) {
        if (chart_delete_note(&g->chart, &g->note_index)) {
          g->edit_dirty = true;
          snprintf(g->edit_msg, sizeof g->edit_msg, "NOTE DELETED");
          g->edit_msg_ms = 1200u;
        }
      }
      if (down & 8)
        g->edit_save_req = true;
      if (down & 256)
        g->edit_snap = (uint8_t)((g->edit_snap + 1) % 3);
      if (down & 512)
        g->edit_sub = 1;
    } else if (g->edit_sub == 1) {
      /* Tool 1: MOVE XY + ENTRY ANGLE */
      if (back || (down & 4)) {
        g->edit_sub = 0;
        return NOTES;
      }
      if (down & 256) {
        g->edit_sub = 0;
        return NOTES;
      }
      if (down & 512) {
        g->edit_sub = 2;
        return NOTES;
      }
      if (g->chart.count && g->note_index >= 0 &&
          (unsigned)g->note_index < g->chart.count) {
        Note *n = &g->chart.notes[g->note_index];
        int dx = (!!(down & 32) - !!(down & 128)) * 8;
        int dy = (!!(down & 64) - !!(down & 16)) * 8;
        if (dx || dy) {
          n->x += dx;
          n->y += dy;
          if (n->x < 0)
            n->x = 0;
          if (n->x > 400)
            n->x = 400;
          if (n->y < 0)
            n->y = 0;
          if (n->y > 240)
            n->y = 240;
          g->edit_dirty = true;
        }
        if (down & 1) {
          n->angle = (n->angle - 15 + 360) % 360;
          g->edit_dirty = true;
        } else if (down & 8) {
          n->angle = (n->angle + 15) % 360;
          g->edit_dirty = true;
        }
      }
    } else if (g->edit_sub == 2) {
      /* Tool 2: NOTE TYPE / HOLD */
      if (down & 512) {
        g->edit_sub = 3;
        return NOTES;
      }
      if (g->chart.count && g->note_index >= 0 &&
          (unsigned)g->note_index < g->chart.count) {
        Note *n = &g->chart.notes[g->note_index];
        int grp = (n->kind / 4) * 4;
        int btn = n->kind & 3;
        bool changed = false;
        if (down & 1) {
          btn = 0;
          changed = true;
        } else if (down & 2) {
          btn = 1;
          changed = true;
        } else if (down & 4) {
          btn = 2;
          changed = true;
        } else if (down & 8) {
          btn = 3;
          changed = true;
        } else if (down & 256) {
          grp = ((grp / 4 + 1) % 3) * 4;
          changed = true;
        }
        if (changed) {
          int nk = grp + btn;
          if (chart_set_note_kind(&g->chart, &g->note_index, nk)) {
            g->edit_kind = (uint8_t)nk;
            g->edit_dirty = true;
          } else {
            snprintf(g->edit_msg, sizeof g->edit_msg, "CHART FULL");
            g->edit_msg_ms = 1200u;
          }
        }
      } else if (down & 256) {
        g->edit_kind = (uint8_t)((g->edit_kind + 4) % 12);
      }
    } else {
      /* Tool 3: PV / BPM / CAMERA / CHANCE */
      if (back || (down & 4)) {
        g->edit_sub = 0;
        return NOTES;
      }
      if (down & 256) {
        g->edit_sub = 2;
        return NOTES;
      }
      if (down & 512) {
        g->edit_sub = 0;
        return NOTES;
      }
      if (down & 16) {
        if (g->edit_bpm < 300)
          g->edit_bpm++;
      } else if (down & 64) {
        if (g->edit_bpm > 60)
          g->edit_bpm--;
      } else if (down & (32 | 128)) {
        int cam = (int)g->pv_state.camera + ((down & 32) ? 1 : 5);
        cam %= 6;
        if (chart_set_event(&g->chart, g->edit_cursor_us, EV_CAMERA,
                            (uint16_t)cam)) {
          g->edit_dirty = true;
          snprintf(g->edit_msg, sizeof g->edit_msg, "CAM CUT %d", cam);
          g->edit_msg_ms = 1000u;
        }
      } else if (down & 2) {
        uint16_t next_ch = g->pv_state.chance ? 0u : 1u;
        if (chart_set_event(&g->chart, g->edit_cursor_us, EV_CHANCE, next_ch)) {
          g->edit_dirty = true;
          snprintf(g->edit_msg, sizeof g->edit_msg,
                   next_ch ? "CHANCE ON" : "CHANCE OFF");
          g->edit_msg_ms = 1000u;
        }
      }
    }
    return NOTES;
  }

  if (mode == OPTIONS) {
    if (back) {
      if (g->save.install_data && !g->test_catalog) {
        g->save.install_data = 0;
        g->popup_kind = POPUP_OPT_INSTALL_MISS;
        g->popup_ret_mode = HOME;
        return OPTIONS;
      }
      if (!g->opt_autosave_entry && g->save.autosave && !g->test_catalog) {
        g->popup_kind = g->has_save ? POPUP_OPT_AUTOSAVE_ON : POPUP_OPT_NO_SYS;
        if (!g->has_save)
          g->save.autosave = 0;
        g->popup_ret_mode = HOME;
        return OPTIONS;
      }
      return HOME;
    }
    g->option_sel = (g->option_sel + OPTION_COUNT + !!(down & 64) - !!(down & 16)) % OPTION_COUNT;
    int inc = !!(down & 32), dec = !!(down & 128);
    if (g->option_sel == 0 && (inc || dec)) {
      int v = (int)g->save.pv_bgm_vol + (inc ? 10 : -10);
      g->save.pv_bgm_vol = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
    } else if (g->option_sel == 1 && (inc || dec)) {
      int v = (int)g->save.sys_bgm_vol + (inc ? 10 : -10);
      g->save.sys_bgm_vol = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
    } else if (g->option_sel == 2 && (inc || dec)) {
      int v = (int)g->save.se_vol + (inc ? 10 : -10);
      g->save.se_vol = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
    } else if (g->option_sel == 3 && (inc || dec || ok)) {
      g->save.autosave = !g->save.autosave;
    } else if (g->option_sel == 4 && (inc || dec || ok)) {
      g->save.install_data = !g->save.install_data;
    } else if (g->option_sel == 5 && ok) {
      g->popup_kind = POPUP_OPT_IMPORT;
    } else if (g->option_sel == 6 && ok) {
      g->popup_kind = POPUP_OPT_TRANSFER;
    } else if (g->option_sel == 7) {
      adjust_options(g, inc, dec, false);
    } else if (g->option_sel == 8 && (inc || dec || ok)) {
      adjust_options(g, false, false, true);
    } else if (g->option_sel == 9 && (inc || dec || ok)) {
      g->save.lang ^= 1u;
    } else if (g->option_sel == 10 && (inc || dec || ok)) {
      g->save.psp_notes ^= 1u;
    } else if (g->option_sel==OPT_GRAPHICS && (inc || dec || ok)) {
      g->graphics=(g->graphics+(dec?VIDEO_COUNT-1:1))%VIDEO_COUNT;
    } else if (g->option_sel==OPT_FPS && (inc || dec || ok)) {
      g->fps60=!g->fps60;
    }
    if (toggle)
      adjust_options(g, false, false, true);
    return OPTIONS;
  }

  return mode;
}

// Preserve every edge even when two taps have the same coordinates.
// Only the touchscreen supplies the matching direction for a W note.
bool rhythm_judge_batch(Game *g, int t, const RhythmTouch *touch,
                        unsigned physical, unsigned down, unsigned up) {
  unsigned previous=touch->initial & 15u;
  bool hit=false;
  for (unsigned i=0;i<touch->count;i++) {
    unsigned zone=touch->changes[i]&15u;
    unsigned released=previous & ~zone & ~physical;
    unsigned press=zone & ~previous;
    unsigned held=physical | zone;
    if (press && g->next<g->chart.count) {
      unsigned kind=g->chart.notes[g->next].kind;
      if (kind>=4 && kind<8 && press==(1u<<(kind-4)))
        held |= press<<4;
    }
    if (press || released)
      hit |= judge(g,t,press,released,held);
    down &= ~press;
    previous=zone;
  }
  up &= ~previous;
  if (!touch->count || down || up)
    hit |= judge(g,t,down,up,physical|previous);
  return hit;
}
