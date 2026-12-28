#pragma once
#include "cpk.h"
enum {
  EV_CAMERA = 1,
  EV_MOTION = 2,
  EV_CHANCE = 3,
  EV_LYRIC = 4,
  EV_FIELD = 5,
  EV_VISIBLE = 6,
  EV_SUB_MOTION,
  EV_SUB_VISIBLE
};
enum { MAX_PV_EVENTS = 512 };
typedef struct {
  int spawn, hit, x, y, angle, kind;
  bool release;
  int cycles, distance, amplitude;
} Note;
typedef struct {
  int time;
  uint16_t id;
  uint8_t kind;
} PvEvent;
typedef struct {
  int time;
  uint32_t ms;
  uint8_t id, prev;
} FaceKey;
typedef struct {
  FaceKey keys[2048];
  unsigned count;
} FaceTrack;
typedef struct {
  int time;
  uint8_t id;
} ExprKey;
typedef struct {
  int time;
  uint32_t ms;
  uint8_t mode;
  uint16_t weight;
} GazeKey;
typedef struct {
  float mix;
  unsigned prev, id;
} FacePose;
typedef struct {
  FacePose face[2][2];
  float face_w[2][17];
  float mayu_w[2][6];
  float eye_w[2][4];
  uint16_t camera, motion, lyric, field;
  int camera_start_us, motion_start_us;
  uint16_t sub_motion;
  int sub_start_us;
  bool chance, hidden, sub_hidden;
  unsigned progress;
} PvState;
typedef struct {
  FaceTrack face[2][2];
  ExprKey expr[2][128];
  unsigned expr_count[2];
  GazeKey gaze[2][128];
  unsigned gaze_count[2];
  Note notes[1024];
  PvEvent events[MAX_PV_EVENTS];
  unsigned count, event_count;
  int start, duration;
} Chart;
bool dsc_parse(Chart *chart, const int32_t *w, size_t words);
void dsc_state_at(const Chart *chart, int us, PvState *out);
bool edit_chart_exists(const char *dir, int pv);
bool edit_chart_save(const char *dir, int pv, int diff, const Chart *chart);
bool edit_chart_load(const char *dir, int pv, Chart *chart);
bool edit_chart_delete(const char *dir, int pv);
void chart_sort_keep_index(Chart *c, int *idx);
bool chart_add_note(Chart *c, int hit_us, int kind, int x, int y, int *out_idx);
bool chart_delete_note(Chart *c, int *idx);
bool chart_set_note_kind(Chart *c, int *idx, int new_kind);
int chart_nearest_note(const Chart *c, int t_us);
bool chart_set_event(Chart *c, int us, uint8_t kind, uint16_t id);
