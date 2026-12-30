#pragma once
#include "game/game.h"
enum {
  MENU,
  PLAY,
  LOADING,
  RESULT,
  FAIL,
  PAUSED,
  BOOT,
  TITLE,
  HOME,
  CONFIRM,
  PV_START,
  MODULE,
  OPTIONS,
  RECORDS,
  NOTICE,
  OPENING,
  RHYTHM,
  PREPARE,
  DEMO,
  ENDING,
  ROOM,
  SHOP,
  EDIT,
  LINK_MENU,
  DATA_INFO,
  EXTRA,
  DETAILS,
  NOTES,
  MENU_DIFF,
  ONBOARD,
  MODULE_LIST,
  HELP_SELECT,
  ROOM_INSIDE,
  RECORDS_SUB,
  EDIT_SELECT
};
enum { UI_KEY_START = 1u << 10, UI_KEY_SELECT = 1u << 11 };
unsigned ui_touch(int mode, int x, int y);
bool ui_bottom_dirty(int *x0, int *x1);
enum { HOME_SAVE = 8, HOME_TITLE = 9, HOME_COUNT = 10 };
void draw(Game *g, int mode, int t, uint16_t *top, uint16_t *bottom,
          unsigned keys);
extern bool transparent_play;
bool front_mode(int mode);
int front_input(Game *g, int mode, unsigned down, bool start, bool back,
                bool toggle);

typedef struct {
  unsigned index, zone, initial, count, changes[8], wrap;
  bool ready, full;
} RhythmTouch;
// Eight calibrated coordinate/contact pairs in HID ring order.
unsigned rhythm_touch_read(RhythmTouch *state, const volatile unsigned *pairs,
                           unsigned latest, unsigned *pressed);

bool rhythm_judge_batch(Game *g, int t, const RhythmTouch *touch,
                        unsigned physical, unsigned down, unsigned up);

enum { TELEPORT_MS = 1500 };
void ui_teleport(uint16_t *top, unsigned ms);
