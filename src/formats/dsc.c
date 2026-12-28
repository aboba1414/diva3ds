#include "dsc.h"
#include <stdlib.h>
#include <string.h>
static const float kFaceTable[21][9] = {
    {1.000f, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 1.000f, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 1.000f, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 1.000f, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 1.000f, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 1.000f, 0, 0, 0},
    {1.000f, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0.086f, 0, 0.344f, 0, 0.280f, 0, 0, 0},
    {0.172f, 0.237f, 0, 0, 0, 0.161f, 0, 0, 0},
    {0, 0, 0, 0.591f, 0, 0.763f, 0, 0, 0.226f},
    {0, 0, 0, 0.430f, 0, 0.505f, 0, 0, 0},
    {0, 0, 0, 0.645f, 0, 0.645f, 0, 0, 0},
    {0.237f, 0.172f, 0, 1.000f, 0, 0, 0, 0, 0.043f},
    {0, 0, 0, 0, 0, 0, 1.000f, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 1.000f, 0},
    {0.400f, 0.020f, 0, 0, 0, 0.640f, 0, 0, 0},
    {0.570f, 0.086f, 0, 0, 0, 0, 0, 0, 0.441f},
    {0.656f, 0.118f, 0, 0, 0, 0, 0, 0, 0},
    {0.570f, 0.086f, 0, 0, 0, 0, 0, 0, 0.376f},
    {0.430f, 0, 0, 0.230f, 0, 0, 0, 0, 0},
    {0.430f, 0, 0, 0.230f, 0, 0, 0, 0, 0}};
static const float kMayuTable[21][6] = {
    {1.000f, 0, 0, 0, 0, 0},          {0, 1.000f, 0, 0, 0, 0},
    {0, 0, 1.000f, 0, 0, 0},          {0, 0, 0, 1.000f, 0, 0},
    {0, 0, 0, 0, 1.000f, 0},          {0, 0, 1.000f, 0, 0, 0},
    {0, 1.000f, 0, 0, 0, 0},          {0.484f, 0.226f, 0.097f, 0, 0, 0},
    {0.301f, 0.645f, 0.108f, 0, 0, 0}, {0, 0, 0, 0, 0, 0},
    {0, 0.247f, 1.000f, 0, 0, 0},     {0.215f, 0.280f, 0, 0, 0, 0},
    {0.204f, 0.419f, 0, 0, 0, 0},     {0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0},               {0.100f, 0.300f, 0.650f, 0, 0, 0},
    {0.602f, 0.258f, 0.366f, 0, 0, 0}, {0.828f, 0, 0, 0, 0, 0},
    {0.839f, 0, 0, 0, 0, 0},          {0, 0.516f, 0, 0, 0, 0},
    {0, 0, 1.000f, 0, 0, 0.100f}};
static void push_event(Chart *c, int us, uint8_t kind, uint16_t id) {
  if (c->event_count < MAX_PV_EVENTS)
    c->events[c->event_count++] = (PvEvent){us, id, kind};
}
bool dsc_parse(Chart *c, const int32_t *w, size_t n) {
  // Length plus one, zero denotes unknown instructions.
  static const unsigned char size[48] = {
      1,        2, 5, 3, 3, 3,        12, 4, 3,        7,        [13] = 3, 2,
      [18] = 4, 5, 4, 5, 3, [24] = 2, 1,  3, [29] = 3, [32] = 1, [46] = 4, 4};
  for (int a = 0; a < 2; a++) {
    c->expr_count[a] = 0;
    c->gaze_count[a] = 0;
    for (int j = 0; j < 2; j++)
      c->face[a][j].count = 0;
  }
  c->count = 0;
  c->event_count = 0;
  c->start = -1;
  c->duration = 0;
  int t = 0;
  if (n < 2 || w[0] != 1 || w[1])
    return false;
  while (n) {
    unsigned op = *w;
    if (op >= 48 || !size[op] || size[op] > n)
      return false;
    if (!op) {
      if (c->duration <= 0)
        c->duration = t * 10;
      return n == 1 && c->start >= 0 && c->count;
    }
    if (op == 1) {
      if (w[1] < t || w[1] > 100000000)
        return false;
      t = w[1];
    }
    if ((op == 18 || op == 19) && (unsigned)w[1] < 2) {
      int j = (op == 19);
      FaceTrack *tr = &c->face[w[1]][j];
      int id = j ? w[3] : w[2], ms = j ? w[4] : w[3];
      if ((unsigned)id <= 8 && tr->count < 2048) {
        unsigned n = tr->count++;
        tr->keys[n] = (FaceKey){t * 10, (unsigned)ms < 250000u ? (uint32_t)ms : 0u,
                                (uint8_t)id,
                                n ? tr->keys[n - 1].id : (uint8_t)(j ? 8 : 2)};
      }
    }
    if (op == 22 && (unsigned)w[1] < 2) {
      unsigned ec = c->expr_count[w[1]];
      if (ec < 128u && (unsigned)w[2] <= 21u)
        c->expr[w[1]][ec++] = (ExprKey){t * 10, (uint8_t)w[2]};
      c->expr_count[w[1]] = ec;
    }
    if (op == 21 && (unsigned)w[1] < 2) {
      unsigned gc = c->gaze_count[w[1]];
      if (gc < 128u && (unsigned)w[2] <= 8u)
        c->gaze[w[1]][gc++] =
            (GazeKey){t * 10, (unsigned)w[3] < 250000u ? (uint32_t)w[3] : 0u,
                      (uint8_t)w[2], (uint16_t)(w[4]<0?0:w[4]>1000?1000:w[4])};
      c->gaze_count[w[1]] = gc;
    }
    if (op == 25)
      c->start = t;
    if (op == 4 && w[1] == 0)
      push_event(c, t * 10, EV_VISIBLE, w[2] != 0);
    if (op == 7 && w[1] == 0)
      push_event(c, t * 10, EV_MOTION, (uint16_t)w[2]);
    if (op == 7 && w[1] == 1)
      push_event(c, t * 10, EV_SUB_MOTION, w[2]);
    if (op == 4 && w[1] == 1)
      push_event(c, t * 10, EV_SUB_VISIBLE, w[2] != 0);
    if (op == 13)
      push_event(c, t * 10, EV_CAMERA, (uint16_t)w[2]);
    if (op == 14)
      push_event(c, t * 10, EV_FIELD, (uint16_t)w[1]);
    if (op == 24)
      push_event(c, t * 10, EV_LYRIC, (uint16_t)w[1]);
    if (op == 26 && w[1] == 0)
      push_event(c, t * 10, EV_CHANCE, (uint16_t)(w[2] == 1));
    if (op == 32)
      c->duration = t * 10;
    if (op == 6) {
      if (c->count >= 1024 || (unsigned)w[1] > 11 || (unsigned)w[4] > 480000 ||
          (unsigned)w[5] > 272000 || w[7] < -100 || w[7] > 100 ||
          w[8] < -2000000 || w[8] > 2000000 || w[9] < -50000 || w[9] > 50000 ||
          w[10] <= 0 || w[10] > 10000)
        return false;
      c->notes[c->count++] = (Note){t * 10,      t * 10 + w[10] * 1000,
                                    w[4] / 1200, w[5] * 240 / 272000,
                                    w[6] / 1000, w[1],
                                    w[3] == 1,   w[7],
                                    w[8],        w[9]};
    }
    n -= size[op];
    w += size[op];
  }
  return false;
}
void dsc_state_at(const Chart *c, int us, PvState *out) {
  PvState st = {0};
  for (int a = 0; a < 2; a++) {
    int last_blink_t = -1;
    for (int j = 0; j < 2; j++) {
      const FaceTrack *tr = &c->face[a][j];
      unsigned lo = 0, hi = tr->count;
      while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (tr->keys[mid].time <= us)
          lo = mid + 1;
        else
          hi = mid;
      }
      if (lo) {
        FaceKey k = tr->keys[lo - 1];
        float u = k.ms ? (us - k.time) / (1000.f * k.ms) : 1.f;
        st.face[a][j] =
            (FacePose){u > 1.f ? 1.f : (u < 0.f ? 0.f : u), k.prev, k.id};
        if (j == 0)
          last_blink_t = k.time;
      } else {
        st.face[a][j] = (FacePose){1.f, j ? 8 : 2, j ? 8 : 2};
      }
    }
    /* Combine op 22 expression + op 18 blink + op 19 mouth into face_w/mayu_w */
    unsigned elo = 0, ehi = c->expr_count[a];
    while (elo < ehi) {
      unsigned mid = (elo + ehi) / 2;
      if (c->expr[a][mid].time <= us)
        elo = mid + 1;
      else
        ehi = mid;
    }
    unsigned expr_id = 21u;
    int last_expr_t = -1;
    if (elo) {
      expr_id = c->expr[a][elo - 1].id;
      last_expr_t = c->expr[a][elo - 1].time;
    }
    FacePose bp = st.face[a][0], mp = st.face[a][1];
    float blink = (bp.prev == 1 ? 1.f - bp.mix : 0.f) +
                  (bp.id == 1 ? bp.mix : 0.f);
    if (expr_id < 21u) {
      for (int k = 0; k < 8; k++)
        st.face_w[a][k] = kFaceTable[expr_id][k] * (1.f - blink);
      bool zero_b =
          (last_expr_t > last_blink_t && expr_id != 9u && expr_id != 12u);
      float base16 = zero_b ? 0.f : kFaceTable[expr_id][8];
      st.face_w[a][16] = base16 + (1.f - base16) * blink;
      for (int k = 0; k < 6; k++)
        st.mayu_w[a][k] = kMayuTable[expr_id][k];
    } else {
      st.face_w[a][16] = blink;
    }
    if (mp.prev < 8)
      st.face_w[a][8 + mp.prev] += 1.f - mp.mix;
    if (mp.id < 8)
      st.face_w[a][8 + mp.id] += mp.mix;
    /* op 21 eye gaze -> eye_w[0..3] */
    unsigned glo = 0, ghi = c->gaze_count[a];
    while (glo < ghi) {
      unsigned mid = (glo + ghi) / 2;
      if (c->gaze[a][mid].time <= us)
        glo = mid + 1;
      else
        ghi = mid;
    }
    if (glo) {
      static const uint8_t gmask[9] = {1, 2, 4, 8, 5, 9, 6, 10, 0};
      GazeKey g1 = c->gaze[a][glo - 1];
      float gu = g1.ms ? (us - g1.time) / (1000.f * g1.ms) : 1.f;
      if (gu > 1.f)
        gu = 1.f;
      if (gu < 0.f)
        gu = 0.f;
      float w1 = (g1.weight * .001f) * gu;
      uint8_t m1 = g1.mode < 9 ? gmask[g1.mode] : 0;
      for (int k = 0; k < 4; k++)
        st.eye_w[a][k] = (m1 & (1u << k)) ? w1 : 0.f;
      if (glo >= 2u && gu < 1.f) {
        GazeKey g0 = c->gaze[a][glo - 2];
        float w0 = (g0.weight * .001f) * (1.f - gu);
        uint8_t m0 = g0.mode < 9 ? gmask[g0.mode] : 0;
        for (int k = 0; k < 4; k++)
          if (m0 & (1u << k))
            st.eye_w[a][k] += w0;
      }
    }
  }
  for (unsigned i = 0; i < c->event_count; i++) {
    PvEvent e = c->events[i];
    if (e.time > us)
      break;
    switch (e.kind) {
    case EV_SUB_MOTION:
      st.sub_motion = e.id;
      st.sub_start_us = e.time;
      break;
    case EV_SUB_VISIBLE:
      st.sub_hidden = !e.id;
      break;
    case EV_CAMERA:
      st.camera = e.id;
      st.camera_start_us = e.time;
      break;
    case EV_MOTION:
      st.motion = e.id;
      st.motion_start_us = e.time;
      break;
    case EV_CHANCE:
      st.chance = e.id != 0;
      break;
    case EV_LYRIC:
      st.lyric = e.id;
      break;
    case EV_VISIBLE:
      st.hidden = !e.id;
      break;
    case EV_FIELD:
      st.field = e.id;
      break;
    default:
      break;
    }
  }
  if (c->duration > 0 && us > 0) {
    int64_t pct = (int64_t)us * 100 / c->duration;
    st.progress = pct > 100 ? 100 : (unsigned)pct;
  }
  *out = st;
}
static uint32_t edit_crc32(const void *data, size_t len) {
  const uint8_t *p = (const uint8_t *)data;
  uint32_t crc = 0xffffffffu;
  for (size_t i = 0; i < len; i++) {
    crc ^= p[i];
    for (int b = 0; b < 8; b++)
      crc = (crc >> 1) ^ (0xedb88320u & (uint32_t)-(int32_t)(crc & 1u));
  }
  return ~crc;
}
static void put_le32(uint8_t *b, uint32_t v) {
  b[0] = (uint8_t)(v & 0xffu);
  b[1] = (uint8_t)((v >> 8) & 0xffu);
  b[2] = (uint8_t)((v >> 16) & 0xffu);
  b[3] = (uint8_t)((v >> 24) & 0xffu);
}
static uint32_t get_le32(const uint8_t *b) {
  return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) |
         ((uint32_t)b[3] << 24);
}
static bool edit_path(char *out, size_t cap, const char *dir, int pv,
                      const char *sfx) {
  if (!dir || pv <= 0)
    return false;
  int len = snprintf(out, cap, "%s/edit_pv%d.bin%s", dir, pv, sfx ? sfx : "");
  return len >= 0 && (size_t)len < cap;
}
bool edit_chart_exists(const char *dir, int pv) {
  char path[256];
  if (!edit_path(path, sizeof path, dir, pv, ""))
    return false;
  FILE *f = fopen(path, "rb");
  if (!f)
    return false;
  fclose(f);
  return true;
}
bool edit_chart_delete(const char *dir, int pv) {
  char path[256];
  if (!edit_path(path, sizeof path, dir, pv, ""))
    return false;
  return remove(path) == 0;
}
bool edit_chart_save(const char *dir, int pv, int diff, const Chart *chart) {
  if (!chart || chart->count > 1024u)
    return false;
  char path[256], tmp[264], bak[264];
  if (!edit_path(path, sizeof path, dir, pv, "") ||
      !edit_path(tmp, sizeof tmp, dir, pv, ".tmp") ||
      !edit_path(bak, sizeof bak, dir, pv, ".bak"))
    return false;
  unsigned n = chart->count;
  size_t body_sz = (size_t)n * 36u;
  uint8_t *buf = body_sz ? (uint8_t *)malloc(body_sz) : NULL;
  if (body_sz && !buf)
    return false;
  for (unsigned i = 0; i < n; i++) {
    const Note *nt = &chart->notes[i];
    uint8_t *r = buf + (size_t)i * 36u;
    int kind_p = (nt->kind & 0xff) | (nt->release ? 0x100 : 0);
    put_le32(r + 0, (uint32_t)nt->spawn);
    put_le32(r + 4, (uint32_t)nt->hit);
    put_le32(r + 8, (uint32_t)nt->x);
    put_le32(r + 12, (uint32_t)nt->y);
    put_le32(r + 16, (uint32_t)nt->angle);
    put_le32(r + 20, (uint32_t)kind_p);
    put_le32(r + 24, (uint32_t)nt->cycles);
    put_le32(r + 28, (uint32_t)nt->distance);
    put_le32(r + 32, (uint32_t)nt->amplitude);
  }
  uint8_t hdr[32];
  memset(hdr, 0, sizeof hdr);
  memcpy(hdr, "DV3E", 4);
  put_le32(hdr + 4, 1u);
  put_le32(hdr + 8, (uint32_t)pv);
  put_le32(hdr + 12, (uint32_t)(diff & 3));
  put_le32(hdr + 16, n);
  put_le32(hdr + 20, edit_crc32(buf, body_sz));
  FILE *f = fopen(tmp, "wb");
  if (!f) {
    free(buf);
    return false;
  }
  bool ok = fwrite(hdr, 1, sizeof hdr, f) == sizeof hdr &&
            (!body_sz || fwrite(buf, 1, body_sz, f) == body_sz);
  if (fclose(f) != 0)
    ok = false;
  free(buf);
  if (!ok) {
    remove(tmp);
    return false;
  }
  if (rename(tmp, path) != 0) {
    remove(bak);
    bool has_bak = (rename(path, bak) == 0);
    if (!has_bak)
      remove(path);
    if (rename(tmp, path) != 0) {
      if (has_bak)
        rename(bak, path);
      remove(tmp);
      return false;
    }
    if (has_bak)
      remove(bak);
  }
  return true;
}
bool edit_chart_load(const char *dir, int pv, Chart *chart) {
  if (!chart)
    return false;
  char path[256];
  if (!edit_path(path, sizeof path, dir, pv, ""))
    return false;
  FILE *f = fopen(path, "rb");
  if (!f)
    return false;
  uint8_t hdr[32];
  bool ok = fread(hdr, 1, sizeof hdr, f) == sizeof hdr &&
            memcmp(hdr, "DV3E", 4) == 0 && get_le32(hdr + 4) == 1u &&
            (int)get_le32(hdr + 8) == pv;
  unsigned n = ok ? get_le32(hdr + 16) : 0u;
  uint32_t want_crc = ok ? get_le32(hdr + 20) : 0u;
  if (!ok || n > 1024u) {
    fclose(f);
    return false;
  }
  size_t body_sz = (size_t)n * 36u;
  uint8_t *buf = body_sz ? (uint8_t *)malloc(body_sz) : NULL;
  if (body_sz && !buf) {
    fclose(f);
    return false;
  }
  ok = !body_sz || fread(buf, 1, body_sz, f) == body_sz;
  fclose(f);
  if (!ok || edit_crc32(buf, body_sz) != want_crc) {
    free(buf);
    return false;
  }
  Note *tmp_notes = n ? (Note *)malloc((size_t)n * sizeof(Note)) : NULL;
  if (n && !tmp_notes) {
    free(buf);
    return false;
  }
  for (unsigned i = 0; i < n; i++) {
    const uint8_t *r = buf + (size_t)i * 36u;
    Note nt;
    nt.spawn = (int)get_le32(r + 0);
    nt.hit = (int)get_le32(r + 4);
    nt.x = (int)get_le32(r + 8);
    nt.y = (int)get_le32(r + 12);
    nt.angle = (int)get_le32(r + 16);
    int kind_p = (int)get_le32(r + 20);
    nt.kind = kind_p & 0xff;
    nt.release = (kind_p & 0x100) != 0;
    nt.cycles = (int)get_le32(r + 24);
    nt.distance = (int)get_le32(r + 28);
    nt.amplitude = (int)get_le32(r + 32);
    if (nt.kind < 0 || nt.kind > 11 || nt.x < 0 || nt.x > 400 || nt.y < 0 ||
        nt.y > 240 || nt.spawn < 0 || nt.hit <= nt.spawn ||
        nt.hit > 600000000) {
      free(tmp_notes);
      free(buf);
      return false;
    }
    if (nt.cycles < -100)
      nt.cycles = -100;
    if (nt.cycles > 100)
      nt.cycles = 100;
    if (nt.distance < -2000000)
      nt.distance = -2000000;
    if (nt.distance > 2000000)
      nt.distance = 2000000;
    if (nt.amplitude < -50000)
      nt.amplitude = -50000;
    if (nt.amplitude > 50000)
      nt.amplitude = 50000;
    tmp_notes[i] = nt;
  }
  free(buf);
  if (n)
    memcpy(chart->notes, tmp_notes, (size_t)n * sizeof(Note));
  free(tmp_notes);
  chart->count = n;
  int dummy = 0;
  chart_sort_keep_index(chart, &dummy);
  return true;
}
void chart_sort_keep_index(Chart *c, int *idx) {
  if (!c || c->count > 1024u)
    return;
  int tracked = (idx && *idx >= 0 && (unsigned)*idx < c->count) ? *idx : 0;
  for (unsigned i = 1; i < c->count; i++) {
    Note key = c->notes[i];
    bool is_tr = ((int)i == tracked);
    int j = (int)i - 1;
    while (j >= 0 &&
           (c->notes[j].hit > key.hit ||
            (c->notes[j].hit == key.hit && c->notes[j].release && !key.release))) {
      c->notes[j + 1] = c->notes[j];
      if (j == tracked)
        tracked = j + 1;
      j--;
    }
    c->notes[j + 1] = key;
    if (is_tr)
      tracked = j + 1;
  }
  if (idx)
    *idx = tracked;
}
static int find_hold_pair(const Chart *c, int i) {
  if (!c || i < 0 || (unsigned)i >= c->count)
    return -1;
  const Note *n = &c->notes[i];
  if (n->kind < 8)
    return -1;
  int depth = 1;
  if (n->release) {
    for (int j = i - 1; j >= 0; j--) {
      if (c->notes[j].kind != n->kind)
        continue;
      if (c->notes[j].release)
        depth++;
      else if (--depth == 0)
        return j;
    }
  } else {
    for (unsigned j = (unsigned)i + 1; j < c->count; j++) {
      if (c->notes[j].kind != n->kind)
        continue;
      if (!c->notes[j].release)
        depth++;
      else if (--depth == 0)
        return (int)j;
    }
  }
  return -1;
}
bool chart_add_note(Chart *c, int hit_us, int kind, int x, int y,
                    int *out_idx) {
  if (!c || c->count > 1024u)
    return false;
  if (kind < 0)
    kind = 0;
  if (kind > 11)
    kind = 11;
  if (x < 0)
    x = 0;
  if (x > 400)
    x = 400;
  if (y < 0)
    y = 0;
  if (y > 240)
    y = 240;
  if (hit_us < 100000)
    hit_us = 100000;
  if (hit_us > 599500000)
    hit_us = 599500000;
  unsigned need = (kind >= 8) ? 2u : 1u;
  if (c->count + need > 1024u)
    return false;
  int sp = hit_us - 1000000;
  if (sp < 0)
    sp = 0;
  if (hit_us <= sp)
    hit_us = sp + 10000;
  int idx = (int)c->count;
  c->notes[c->count++] = (Note){sp, hit_us, x, y, 0, kind, false, 0, 200000, 0};
  if (kind >= 8) {
    int rhit = hit_us + 500000;
    int rsp = rhit - 1000000;
    if (rsp < 0)
      rsp = 0;
    if (rhit <= rsp)
      rhit = rsp + 10000;
    c->notes[c->count++] = (Note){rsp, rhit, x, y, 0, kind, true, 0, 200000, 0};
  }
  chart_sort_keep_index(c, &idx);
  if (out_idx)
    *out_idx = idx;
  return true;
}
static void remove_at(Chart *c, int pos) {
  if (pos < 0 || (unsigned)pos >= c->count)
    return;
  for (unsigned j = (unsigned)pos; j + 1 < c->count; j++)
    c->notes[j] = c->notes[j + 1];
  c->count--;
}
bool chart_delete_note(Chart *c, int *idx) {
  if (!c || !idx || c->count == 0 || *idx < 0 || (unsigned)*idx >= c->count)
    return false;
  int i = *idx;
  int pair = find_hold_pair(c, i);
  if (pair >= 0) {
    if (pair > i) {
      remove_at(c, pair);
      remove_at(c, i);
    } else {
      remove_at(c, i);
      remove_at(c, pair);
      i = pair;
    }
  } else {
    remove_at(c, i);
  }
  if (c->count == 0)
    *idx = 0;
  else if ((unsigned)i >= c->count)
    *idx = (int)c->count - 1;
  else
    *idx = i;
  return true;
}
bool chart_set_note_kind(Chart *c, int *idx, int new_kind) {
  if (!c || !idx || c->count == 0 || *idx < 0 || (unsigned)*idx >= c->count)
    return false;
  if (new_kind < 0)
    new_kind = 0;
  if (new_kind > 11)
    new_kind = 11;
  int i = *idx;
  Note *n = &c->notes[i];
  if (n->kind == new_kind)
    return true;
  bool was_hold = (n->kind >= 8);
  bool is_hold = (new_kind >= 8);
  if (was_hold && !is_hold) {
    int pair = find_hold_pair(c, i);
    bool was_rel = n->release;
    if (was_rel && pair >= 0) {
      n->hit = c->notes[pair].hit;
      n->spawn = c->notes[pair].spawn;
      n->x = c->notes[pair].x;
      n->y = c->notes[pair].y;
    }
    n->kind = new_kind;
    n->release = false;
    if (pair >= 0) {
      remove_at(c, pair);
      if (pair < i)
        i--;
    }
  } else if (was_hold && is_hold) {
    int pair = find_hold_pair(c, i);
    n->kind = new_kind;
    if (pair >= 0)
      c->notes[pair].kind = new_kind;
  } else if (!was_hold && is_hold) {
    if (c->count + 1 > 1024u)
      return false;
    if (n->hit > 599500000) {
      n->hit = 599500000;
      if (n->spawn >= n->hit)
        n->spawn = n->hit - 10000;
    }
    n->kind = new_kind;
    n->release = false;
    int rhit = n->hit + 500000;
    int rsp = rhit - 1000000;
    if (rsp < 0)
      rsp = 0;
    if (rhit <= rsp)
      rhit = rsp + 10000;
    c->notes[c->count++] =
        (Note){rsp, rhit, n->x, n->y, n->angle, new_kind, true, n->cycles,
               n->distance, n->amplitude};
  } else {
    n->kind = new_kind;
    n->release = false;
  }
  chart_sort_keep_index(c, &i);
  *idx = i;
  return true;
}
int chart_nearest_note(const Chart *c, int t_us) {
  if (!c || c->count == 0)
    return 0;
  int best = 0;
  int64_t best_d = (int64_t)c->notes[0].hit - t_us;
  if (best_d < 0)
    best_d = -best_d;
  for (unsigned i = 1; i < c->count; i++) {
    int64_t d = (int64_t)c->notes[i].hit - t_us;
    if (d < 0)
      d = -d;
    if (d < best_d) {
      best_d = d;
      best = (int)i;
    }
  }
  return best;
}
bool chart_set_event(Chart *c, int us, uint8_t kind, uint16_t id) {
  if (!c)
    return false;
  if (us < 0)
    us = 0;
  if (us > 600000000)
    us = 600000000;
  for (unsigned i = 0; i < c->event_count; i++) {
    int d = c->events[i].time - us;
    if (d < 0)
      d = -d;
    if (c->events[i].kind == kind && d <= 50000) {
      c->events[i].id = id;
      return true;
    }
  }
  if (c->event_count >= MAX_PV_EVENTS)
    return false;
  unsigned ins = c->event_count;
  while (ins > 0 && c->events[ins - 1].time > us) {
    c->events[ins] = c->events[ins - 1];
    ins--;
  }
  c->events[ins] = (PvEvent){us, id, kind};
  c->event_count++;
  return true;
}
