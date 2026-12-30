// Internal IGB visitor. Keep only the selected Enbaya stream and camera keys.
#include "enb/enbaya.h"
typedef struct {
  float time, v[3], r[4];
} Key;
typedef struct {
  float time, fov;
} Lens;
typedef struct {
  bool quaternion;
  Key *keys;
  Lens *lens;
  unsigned n, nf;
  float fov;
} Cut;
typedef struct {
  uint8_t *data;
  enb_anim_context *ctx;
  int track[MAX_BONE];
  float duration;
} Stream;
typedef struct {
  float *times, *pos, *rot;
  unsigned n;
  bool has_pos;
} SeqTrack;
typedef struct {
  SeqTrack track[MAX_BONE];
  float duration;
} SeqClip;
struct Motion {
  Motion *partner;
  const Rig *rig;
  Stream body[64], hair[64];
  SeqClip seq[6];
  Cut cut[256];
};
void motion_free(Motion *m) {
  if (!m)
    return;
  for (int i = 0; i < 64; i++) {
    enb_free(&m->body[i].ctx);
    free(m->body[i].data);
    enb_free(&m->hair[i].ctx);
    free(m->hair[i].data);
  }
  for (int s = 0; s < 6; s++)
    for (int j = 0; j < MAX_BONE; j++) {
      free(m->seq[s].track[j].times);
      free(m->seq[s].track[j].pos);
      free(m->seq[s].track[j].rot);
    }
  for (unsigned i = 0; i < 256; i++) {
    free(m->cut[i].keys);
    free(m->cut[i].lens);
  }
  motion_free(m->partner);
  free(m);
}
static void read_body(Stream *clips, File *f, const Rig *s, bool hair, bool room) {
  unsigned first = hair ? s->body_bones : 0,
           last = hair ? s->nb : s->body_bones;
  for (unsigned i = 0; i < f->count; i++) {
    Obj a = obj(f, i);
    if (!is(a, "igAnimation"))
      continue;
    if (field(a,0)>=f->nn) continue;
    const char *name=f->names[field(a,0)];
    unsigned index;
    if (room) {
      static const char *const actions[]={"stand_motion00","stand00_stretch01","stand00_walk01","stand00_dance","stand00_walk02","stand_motion01"};
      for(index=0;index<6 && strcmp(name,actions[index]);index++) {}
      if (index==6) continue;
    }
    else if (sscanf(name,"miku_song%u",&index)!=1) continue;
    if(index>=64) continue;
    Stream *m = clips + index;
    Obj list = ref(f, a, 3);
    unsigned n = field(list, 0);
    if (!n || n > 128)
      continue;
    Obj blob = {0};
    int map[MAX_BONE];
    unsigned matched = 0;
    for (unsigned j = first; j < last; j++)
      map[j] = -1;
    for (unsigned k = 0; k < n; k++) {
      Obj tr = obj(f, item(f, list, k)), src = ref(f, tr, 1);
      if (!is(src, "igEnbayaTransformSource") || field(tr, 0) >= f->nn ||
          field(src, 0) >= n)
        continue;
      Obj b = ref(f, ref(f, src, 1), 0);
      if (!blob.p)
        blob = b;
      if (b.p != blob.p)
        continue;
      for (unsigned j = first; j < last; j++)
        if (map[j] < 0 && !strcmp(s->bones[j].name, f->names[field(tr, 0)])) {
          map[j] = field(src, 0);
          matched++;
        }
    }
    if (!matched || map[first] < 0 || blob.len < 80 ||
        field(blob, 0) != 0x100a9da4 || field(blob, 1) != n ||
        field(blob, 4) != 30 || field(blob, 18) != n)
      continue;
    uint64_t len = 80;
    for (int k = 5; k <= 18; k++)
      len += field(blob, k);
    float duration = real(blob.p + 12);
    if (len != blob.len ||
        !(duration > 0 && duration > m->duration && duration < 600))
      continue;
    uint8_t *data = malloc(len);
    if (!data)
      continue;
    memcpy(data, blob.p, len);
    enb_anim_context *ctx = NULL;
    if (enb_initialize(data, &ctx)) {
      free(data);
      continue;
    }
    enb_free(&m->ctx);
    free(m->data);
    m->data = data;
    m->ctx = ctx;
    m->duration = duration;
    memcpy(m->track + first, map + first, (last - first) * sizeof(int));
  }
}
static float seconds(Obj ticks, unsigned k) {
  return (
      float)(((uint64_t)field(ticks, k * 2 + 1) << 32 | field(ticks, k * 2)) *
             1e-9);
}
static void read_cuts(Motion *m, File *f) {
  for (unsigned i = 0; i < f->count; i++) {
    Obj tr = obj(f, i);
    unsigned id;
    if (!is(tr, "igTransform") || field(tr, 0) >= f->nn ||
        sscanf(f->names[field(tr, 0)], "camera_%u", &id) != 1 || id >= 256)
      continue;
    unsigned camid = item(f, ref(f, tr, 3), 0);
    Obj cam = obj(f, camid), seq = ref(f, tr, 21);
    if (is(cam, "igCamera") && cam.len >= 20 && tr.len >= 80 && !seq.p &&
        !m->cut[id].keys) {
      Cut *c = m->cut + id;
      c->keys = calloc(1, sizeof(Key));
      if (!c->keys)
        continue;
      c->n = 1;
      c->fov = real(cam.p + 16);
      memcpy(c->keys->v, tr.p + 64, 12);
      c->keys->r[0] = atan2f(real(tr.p + 40), real(tr.p + 56)) * 57.29578f;
      c->keys->r[1] = asinf(fminf(1, fmaxf(-1, -real(tr.p + 24)))) * 57.29578f;
      c->keys->r[2] = atan2f(real(tr.p + 20), real(tr.p + 16)) * 57.29578f;
      continue;
    }
    if (!is(cam, "igCamera") || cam.len < 20 ||
        !is(seq, "igTransformSequence1_5"))
      continue;
    Obj tl = ref(f, seq, 11), ticks = ref(f, tl, 2),
        pos = ref(f, ref(f, seq, 0), 2), rot = ref(f, ref(f, seq, 1), 2);
    unsigned n = field(tl, 0);
    Cut *c = &m->cut[id];
    if (c->keys || !n || n > 12000 || ticks.len < 8 * n || pos.len < 12 * n ||
        rot.len < 16 * n)
      continue;
    c->keys = calloc(n, sizeof(Key));
    if (!c->keys)
      continue;
    c->quaternion = field(seq, 15) == 11;
    c->n = n;
    c->fov = real(cam.p + 16);
    for (unsigned k = 0; k < n; k++) {
      Key *q = c->keys + k;
      q->time = seconds(ticks, k);
      memcpy(q->v, pos.p + 12 * k, 12);
      memcpy(q->r, rot.p + 16 * k, 16);
    }
    for (unsigned j = 0; j < f->count; j++) {
      Obj pump = obj(f, j);
      if (!is(pump, "igDataPump") || field(pump, 0) != camid)
        continue;
      Obj src = ref(f, ref(f, pump, 3), 1), times = ref(f, src, 0),
          ts = ref(f, times, 2), values = ref(f, ref(f, src, 7), 2);
      unsigned count = field(times, 0);
      if (!count || count > 12000 || ts.len < 8 * count ||
          values.len < 4 * count)
        continue;
      c->lens = calloc(count, sizeof(Lens));
      if (!c->lens)
        break;
      c->nf = count;
      for (unsigned k = 0; k < count; k++)
        c->lens[k] = (Lens){seconds(ts, k), real(values.p + 4 * k)};
      break;
    }
  }
}
static void read_clip(Motion *m, Cpk *c, const char *name, const Rig *s) {
  const CpkEntry *e = cpk_find(c, name);
  if (!e || e->size > 8 * 1024 * 1024)
    return;
  uint8_t *b = malloc(e->size);
  File f = {0};
  if (b && cpk_extract(c, e, b, e->size, NULL, 0) && parse(&f, b, e->size)) {
    if (s) {
      bool hair = strstr(name, "head") != NULL;
      read_body(hair ? m->hair : m->body, &f, s, hair, !strncmp(name,"stand",5) || !strncmp(name,"Ex_stand",8));
    } else
      read_cuts(m, &f);
  }
  free(f.obj);
  free(f.names);
  free(f.material);
  free(b);
}
static void read_seq_file(Motion *m, Cpk *c, const char *name, const Rig *s,
                          bool hair, bool all_bones) {
  const CpkEntry *e = cpk_find(c, name);
  if (!e || e->size > 4 * 1024 * 1024)
    return;
  uint8_t *b = malloc(e->size);
  File f = {0};
  if (b && cpk_extract(c, e, b, e->size, NULL, 0) && parse(&f, b, e->size)) {
    if (!strcmp(name, "ope00_00_00.igb")) {
      read_cuts(m, &f);
      goto cleanup_seq;
    }
    unsigned first = all_bones ? 0 : (hair ? s->body_bones : 0),
             last = all_bones ? s->nb : (hair ? s->nb : s->body_bones);
    for (unsigned i = 0; i < f.count; i++) {
      Obj a = obj(&f, i);
      if (!is(a, "igAnimation") || field(a, 0) >= f.nn)
        continue;
      const char *an = f.names[field(a, 0)];
      int slot = !strcmp(an, "Normal")             ? 0
                 : !strcmp(an, "Good")             ? 1
                 : !strcmp(an, "Bad")              ? 2
                 : !strcmp(an, "miku_fail")        ? 0
                 : !strcmp(an, "miku_clear_01")    ? 1
                 : !strcmp(an, "miku_clear_02")    ? 2
                 : !strcmp(an, "miku_clear_03")    ? 3
                 : !strcmp(an, "miku_clear_04")    ? 4
                 : !strcmp(an, "miku_clear_05")    ? 5
                 : !strcmp(an, "defaultAnimation") ? 0
                                                   : -1;
      if (slot < 0)
        continue;
      SeqClip *clip = &m->seq[slot];
      Obj list = ref(&f, a, 3);
      unsigned tr_n = field(list, 0);
      if (!tr_n || tr_n > 128)
        continue;
      for (unsigned k = 0; k < tr_n; k++) {
        Obj tr = obj(&f, item(&f, list, k));
        if (field(tr, 0) >= f.nn)
          continue;
        Obj seq = ref(&f, tr, 1);
        if (!is(seq, "igTransformSequence1_5"))
          continue;
        const char *tn = f.names[field(tr, 0)];
        int bi = -1;
        for (unsigned j = first; j < last; j++)
          if (!strcmp(s->bones[j].name, tn) ||
              (!strcmp(tn, "L_shouler") &&
               !strcmp(s->bones[j].name, "L_shoulder")) ||
              (!strcmp(tn, "R_shouler") &&
               !strcmp(s->bones[j].name, "R_shoulder")) ||
              (all_bones && j == 0 && strstr(tn, "_root"))) {
            bi = (int)j;
            break;
          }
        if (bi < 0 || clip->track[bi].times)
          continue;
        Obj tl = ref(&f, seq, 11), ticks = ref(&f, tl, 2);
        Obj rl = ref(&f, seq, 1), rbuf = ref(&f, rl, 2);
        unsigned n = field(tl, 0);
        if (!n || n > 1024 || ticks.len < 8 * n || rbuf.len < 16 * n)
          continue;
        Obj pl = ref(&f, seq, 0), pbuf = ref(&f, pl, 2);
        bool has_pos =
            (field(pl, 0) >= n && field(pl, 0) <= 1024 && pbuf.len >= 12 * n);
        float *times = malloc(n * sizeof(float));
        float *rot = malloc(n * 4 * sizeof(float));
        float *pos = has_pos ? malloc(n * 3 * sizeof(float)) : NULL;
        if (!times || !rot || (has_pos && !pos)) {
          free(times);
          free(rot);
          free(pos);
          continue;
        }
        for (unsigned t_i = 0; t_i < n; t_i++)
          times[t_i] = seconds(ticks, t_i);
        memcpy(rot, rbuf.p, n * 16);
        if (has_pos)
          memcpy(pos, pbuf.p, n * 12);
        clip->track[bi] = (SeqTrack){times, pos, rot, n, has_pos};
        if (times[n - 1] > clip->duration)
          clip->duration = times[n - 1];
      }
    }
  }
cleanup_seq:
  free(f.obj);
  free(f.names);
  free(f.material);
  free(b);
}
Motion *motion_load(const char *root, int pv, const Scene *s) {
  static const char *const names[] = {
      "KMB", "YEL", "CFM", "HMG", "RSY", "JBF", "HMS", "STG", "KSY", "M39",
      "UTA", "HKU", "ETE", "TIL", "MLD", "IRH", "CFS", "SPC", "LNF", "UKN",
      "UOL", "HPN", "NNK", "KNH", "PZL", "PLT", "SDK", "BSJ", "MHR", "LLG",
      "STD", "PKB", "TGK", "NMS", "SRG", "RRS", "TTL"};
  Cpk c = {0};
  if (pv < 0) {
    if (!open_archive(&c, root, 3))
      return NULL;
    Motion *m = calloc(1, sizeof *m);
    if (m) {
      Rig main = {.nb = s->nb, .body_bones = s->body_bones};
      if(pv==-7) read_seq_file(m,&c,"ope00_00_00.igb",&main,false,false);
      memcpy(main.bones, s->bones, sizeof main.bones);
      if (is_room_scene(pv)) {
        static const char *const files[] = {
          "stand00_body.igb", "stand00_head00.igb",
          "Ex_stand00_body.igb", "Ex_stand00_head00.igb",
          "Ex_stand01_body.igb", "Ex_stand01_head00.igb"
        };
        for(unsigned i=0;i<6;i++)
          read_clip(m,&c,files[i],&main);
      } else if (pv == -10 || pv == -11) {
        read_seq_file(m, &c, "edit_base_body.igb", &main, false, false);
        if (s->nb > s->body_bones)
          read_seq_file(m, &c, "edit_base_head00.igb", &main, true, false);
      } else if (pv == -3) {
        read_seq_file(m, &c, "TIT_01_00_02.igb", &main, false, true);
        if (s->second.end) {
          m->partner = calloc(1, sizeof *m);
          if (m->partner) {
            m->partner->rig = &s->second;
            read_seq_file(m->partner, &c, "TIT_02_00_02.igb", &s->second, false,
                          true);
          }
        }
      } else if (pv == -4) {
        read_seq_file(m, &c, "TIT_01_00_01.igb", &main, false, true);
        if (s->second.end) {
          m->partner = calloc(1, sizeof *m);
          if (m->partner) {
            m->partner->rig = &s->second;
            read_seq_file(m->partner, &c, "TIT_02_00_01.igb", &s->second, false,
                          true);
          }
        }
      } else if (pv==-5 || pv==-6) {
        read_seq_file(m,&c,pv==-5?"TIT_01_00_03.igb":"TIT_01_00_04.igb",&main,false,true);
        if(s->second.end){
          m->partner=calloc(1,sizeof *m);
          if(m->partner){
            m->partner->rig=&s->second;
            read_seq_file(m->partner,&c,pv==-5?"TIT_02_00_03.igb":"TIT_02_00_04.igb",&s->second,false,true);
          }
        }
      } else if (pv == -2) {
        read_seq_file(m, &c, "TIT_01_00_00.igb", &main, false, true);
      } else {
        unsigned cid = 0;
        if (!strncmp(s->actor_module[0], "skin", 4) &&
            s->actor_module[0][4] >= '0' && s->actor_module[0][4] <= '9' &&
            s->actor_module[0][5] >= '0' && s->actor_module[0][5] <= '9') {
          cid = (unsigned)(s->actor_module[0][4] - '0') * 10u +
                (unsigned)(s->actor_module[0][5] - '0');
          if (cid > 8u)
            cid = 0u;
        }
        char ab[32], ah[32];
        snprintf(ab, sizeof ab, "home%02u_anim_body.igb", cid);
        snprintf(ah, sizeof ah, "home%02u_anim_head00.igb", cid);
        if (!cpk_find(&c, ab))
          strcpy(ab, "home00_anim_body.igb");
        if (!cpk_find(&c, ah))
          strcpy(ah, "home00_anim_head00.igb");
        read_seq_file(m, &c, ab, &main, false, false);
        if (!m->seq[0].track[0].times && strcmp(ab, "home00_anim_body.igb"))
          read_seq_file(m, &c, "home00_anim_body.igb", &main, false, false);
        if (s->nb > s->body_bones)
          read_seq_file(m, &c, ah, &main, true, false);
      }
    }
    cpk_close(&c);
    return m;
  }
  int idx = pv == 37               ? 0
            : pv == 39             ? 1
            : pv == 40             ? 2
            : pv == 41             ? 3
            : pv == 53             ? 4
            : pv == 65             ? 5
            : pv >= 67 && pv <= 97 ? pv - 61
                                   : -1;
  if (idx < 0 || !open_archive(&c, root, 3))
    return NULL;
  Motion *m = calloc(1, sizeof *m);
  char path[80];
  Rig main = {.nb = s->nb, .body_bones = s->body_bones};
  memcpy(main.bones, s->bones, sizeof main.bones);
  if (m) {
    const char *suffix[] = {"body", "body_main", "M_body_main"};
    for (int i = 0; i < 3 && !m->body[0].ctx; i++) {
      snprintf(path, sizeof path, "song%d_anim_%s.igb", pv, suffix[i]);
      read_clip(m, &c, path, &main);
      if (m->body[0].ctx && s->nb > s->body_bones) {
        const char *hair[] = {"head00", "head00_main", "M_head00_main"};
        snprintf(path, sizeof path, "song%d_anim_%s.igb", pv, hair[i]);
        read_clip(m, &c, path, &main);
      }
    }
    const char *prefix = pv == 81 ? "" : "M_";
    snprintf(path, sizeof path, "song%d_anim_%sbody_sub.igb", pv, prefix);
    if (cpk_find(&c, path)) {
      m->partner = calloc(1, sizeof *m);
      if (m->partner) {
        if (s->second.end)
          m->partner->rig = &s->second;
        read_clip(m->partner, &c, path, s->second.end ? &s->second : &main);
        snprintf(path, sizeof path, "song%d_anim_%shead00_sub.igb", pv, prefix);
        read_clip(m->partner, &c, path, s->second.end ? &s->second : &main);
      }
    }
    for (int i = 0; i < 2; i++) {
      snprintf(path, sizeof path, "%s_00_c00_0%dC.igb", names[idx], i);
      read_clip(m, &c, path, NULL);
    }
  }
  cpk_close(&c);
  return m;
}
bool motion_pose(Motion *m, const Scene *s, unsigned id, float t,
                 float out[][12]) {
  if (!m || !id || id > 64 || !m->body[id - 1].ctx)
    return false;
  const Joint *bones = m->rig ? m->rig->bones : s->bones;
  unsigned nb = m->rig ? m->rig->nb : s->nb,
           body = m->rig ? m->rig->body_bones : s->body_bones;
  float world[MAX_BONE][12];
  unsigned head = 0;
  for (unsigned i = 0; i < nb; i++) {
    Stream *stream = i < body ? &m->body[id - 1] : &m->hair[id - 1];
    const Joint *b = bones + i;
    if (!strcmp(b->name, "head"))
      head = i;
    quat_trans q = quat_trans_identity;
    if (!stream->ctx || stream->track[i] < 0 ||
        (stream == &m->hair[id - 1] && b->parent < 0)) {
      unsigned parent = b->parent < 0 ? head : (unsigned)b->parent;
      if (!i)
        return false;
      memcpy(out[i], out[parent], 48);
      for (int r = 0; r < 3; r++) {
        for (int j = 0; j < 3; j++) {
          world[i][4 * r + j] = 0;
          for (int k = 0; k < 3; k++)
            world[i][4 * r + j] += out[i][4 * r + k] * b->inv[4 * k + j];
        }
        world[i][4 * r + 3] = out[i][4 * r + 3];
        for (int j = 0; j < 3; j++)
          world[i][4 * r + 3] += out[i][4 * r + j] * b->origin[j];
      }
      continue;
    }
    float sample = fminf(fmaxf(t, 0), fmaxf(0, stream->duration - 1.f / 30));
    enb_get_component_values(stream->ctx, sample, stream->track[i], &q,
                             QUAT_TRANS_INTERP_LERP, QUAT_TRANS_INTERP_LERP);
    // Inverse Alchemy rotation. Negating w gives the same orientation as
    // conjugation.
    float x = q.quat.x, y = q.quat.y, z = q.quat.z, w = -q.quat.w,
          h = 2.f / fmaxf(.00001f, x * x + y * y + z * z + w * w);
    float local[12] = {1 - h * (y * y + z * z), h * (x * y - z * w),
                       h * (x * z + y * w),     0,
                       h * (x * y + z * w),     1 - h * (x * x + z * z),
                       h * (y * z - x * w),     0,
                       h * (x * z - y * w),     h * (y * z + x * w),
                       1 - h * (x * x + y * y), 0};
    float dest[] = {q.trans.x, q.trans.y, q.trans.z};
    // Rotation tracks are local. Recover the joint offset in the parent bind
    // frame.
    float offset[3] = {0}, inv[12];
    if (b->parent >= 0) {
      memcpy(offset, b->origin, sizeof offset);
      transform(offset, bones[b->parent].inv, false);
    }
    for (int r = 0; r < 3; r++) {
      local[4 * r + 3] = offset[r] + dest[r];
      for (int j = 0; j < 4; j++)
        inv[4 * r + j] = b->inv[j * 4 + r];
    }
    if (b->parent >= 0)
      mul3x4(world[i], world[b->parent], local);
    else
      memcpy(world[i], local, 48);
    mul3x4(out[i], world[i], inv);
  }
  return true;
}
/* Schedule complete actions at the native Enbaya rate, independent of FPS. */
bool room_pose(Motion *m, const Scene *s, float t, float out[][12]) {
  if (!m) return false;
  static const unsigned order[]={0,2,1,5,3,4};
  float period=0;
  for (int i=0;i<6;i++) period+=m->body[i].duration;
  if (!(period>0)) return false;
  float local=fmodf(fmaxf(0,t),period);
  for (int i=0;i<6;i++) {
    unsigned k=order[i];
    float d=m->body[k].duration;
    if (local<d) {
      if (!motion_pose(m,s,k+1,local,out)) return false;
      /* Center long forward paths inside the room while retaining root motion. */
      float offset=k==2 || k==4 ? 4.0f : k==3 ? 2.5f : 0.f;
      // Anchor the actor in the aisle between the bed and the nearer chair.
      for (unsigned j=0;j<s->nb;j++) {
        out[j][3]-=4.15f;
        out[j][11]-=offset;
      }
      return true;
    }
    local-=d;
  }
  return false;
}
bool motion_seq_pose_clamp(Motion *m, const Scene *s, unsigned slot, float t,
                           bool clamp, float out[][12]) {
  if (!m || slot >= 6 || m->seq[slot].duration <= 0.f || !s->nb)
    return false;
  const Joint *bones = m->rig ? m->rig->bones : s->bones;
  unsigned nb = m->rig ? m->rig->nb : s->nb,
           body = m->rig ? m->rig->body_bones : s->body_bones;
  const SeqClip *clip = &m->seq[slot];
  if (!clip->track[0].times)
    return false;
  float st = clamp ? fminf(fmaxf(t, 0.f), clip->duration)
                   : fmodf(fmaxf(t, 0.f), clip->duration);
  float world[MAX_BONE][12];
  unsigned head = 0;
  for (unsigned i = 0; i < nb; i++) {
    const Joint *b = bones + i;
    if (!strcmp(b->name, "head"))
      head = i;
    const SeqTrack *tr = &clip->track[i];
    if (!tr->times || (i >= body && b->parent < 0)) {
      unsigned parent = b->parent < 0 ? head : (unsigned)b->parent;
      if (!i)
        return false;
      memcpy(out[i], out[parent], 48);
      for (int r = 0; r < 3; r++) {
        for (int j = 0; j < 3; j++) {
          world[i][4 * r + j] = 0;
          for (int k = 0; k < 3; k++)
            world[i][4 * r + j] += out[i][4 * r + k] * b->inv[4 * k + j];
        }
        world[i][4 * r + 3] = out[i][4 * r + 3];
        for (int j = 0; j < 3; j++)
          world[i][4 * r + 3] += out[i][4 * r + j] * b->origin[j];
      }
      continue;
    }
    unsigned k = 0;
    while (k + 1 < tr->n && tr->times[k + 1] <= st)
      k++;
    unsigned k1 = k + 1 < tr->n ? k + 1 : k;
    float dt = tr->times[k1] - tr->times[k];
    float u = dt > 0.f ? fminf(1.f, fmaxf(0.f, (st - tr->times[k]) / dt)) : 0.f;
    const float *q0 = tr->rot + k * 4, *q1 = tr->rot + k1 * 4;
    float dot = q0[0] * q1[0] + q0[1] * q1[1] + q0[2] * q1[2] + q0[3] * q1[3];
    float sgn = dot < 0.f ? -1.f : 1.f;
    float x = q0[0] + u * (sgn * q1[0] - q0[0]);
    float y = q0[1] + u * (sgn * q1[1] - q0[1]);
    float z = q0[2] + u * (sgn * q1[2] - q0[2]);
    float w = -(q0[3] + u * (sgn * q1[3] - q0[3]));
    float h = 2.f / fmaxf(.00001f, x * x + y * y + z * z + w * w);
    float local[12] = {1 - h * (y * y + z * z), h * (x * y - z * w),
                       h * (x * z + y * w),     0,
                       h * (x * y + z * w),     1 - h * (x * x + z * z),
                       h * (y * z - x * w),     0,
                       h * (x * z - y * w),     h * (y * z + x * w),
                       1 - h * (x * x + y * y), 0};
    float dest[3] = {0, 0, 0};
    if (tr->has_pos)
      for (int r = 0; r < 3; r++)
        dest[r] =
            tr->pos[k * 3 + r] + u * (tr->pos[k1 * 3 + r] - tr->pos[k * 3 + r]);
    float offset[3] = {0}, inv[12];
    if (b->parent >= 0) {
      memcpy(offset, b->origin, sizeof offset);
      transform(offset, bones[b->parent].inv, false);
    }
    for (int r = 0; r < 3; r++) {
      local[4 * r + 3] = offset[r] + dest[r];
      for (int j = 0; j < 4; j++)
        inv[4 * r + j] = b->inv[j * 4 + r];
    }
    if (b->parent >= 0)
      mul3x4(world[i], world[b->parent], local);
    else
      memcpy(world[i], local, 48);
    mul3x4(out[i], world[i], inv);
  }
  return true;
}
bool motion_seq_pose(Motion *m, const Scene *s, unsigned slot, float t,
                     float out[][12]) {
  return motion_seq_pose_clamp(m, s, slot, t, false, out);
}
static float fraction(float t, float a, float b) {
  return b > a ? fminf(1, fmaxf(0, (t - a) / (b - a))) : 0;
}
bool motion_camera(Motion *m, unsigned id, float t, Shot *out) {
  if (!m || id >= 256 || !m->cut[id].n)
    return false;
  Cut *c = &m->cut[id];
  unsigned k = 0;
  while (k + 1 < c->n && c->keys[k + 1].time <= t)
    k++;
  Key *a = c->keys + k, *b = k + 1 < c->n ? a + 1 : a;
  float u = fraction(t, a->time, b->time), r[3], rad = .01745329252f;
  for (int j = 0; j < 3; j++) {
    out->eye[j] = a->v[j] + u * (b->v[j] - a->v[j]);
    r[j] = rad * (a->r[j] + u * remainderf(b->r[j] - a->r[j], 360));
  }
  float cx = cosf(r[0]), sx = sinf(r[0]), cy = cosf(r[1]), sy = sinf(r[1]),
        cz = cosf(r[2]), sz = sinf(r[2]);
  float back[] = {cz * sy * cx + sz * sx, sz * sy * cx - cz * sx, cy * cx};
  out->up[0] = cz * sy * sx - sz * cx;
  out->up[1] = sz * sy * sx + cz * cx;
  out->up[2] = cy * sx;
  if (c->quaternion) {
    // IGB mode 11 stores the inverse rotation. Interpolate on the short arc.
    float dot = 0, q[4], norm = 0;
    for (int j = 0; j < 4; j++)
      dot += a->r[j] * b->r[j];
    for (int j = 0; j < 4; j++) {
      q[j] = (1 - u) * a->r[j] + (dot < 0 ? -u : u) * b->r[j];
      norm += q[j] * q[j];
    }
    if (!(norm > .0001f))
      return false;
    float x = q[0], y = q[1], z = q[2], w = q[3], h = 2 / norm;
    back[0] = h * (x * z - y * w);
    back[1] = h * (y * z + x * w);
    back[2] = 1 - h * (x * x + y * y);
    out->up[0] = h * (x * y + z * w);
    out->up[1] = 1 - h * (x * x + z * z);
    out->up[2] = h * (y * z - x * w);
  }
  for (int j = 0; j < 3; j++)
    out->target[j] = out->eye[j] - back[j];
  float f = c->fov;
  if (c->nf) {
    k = 0;
    while (k + 1 < c->nf && c->lens[k + 1].time <= t)
      k++;
    Lens *l = c->lens + k;
    f = l->fov;
    if (k + 1 < c->nf)
      f += fraction(t, l->time, l[1].time) * (l[1].fov - f);
  }
  out->fovy = 2 * atanf(tanf(f * rad * .5f) * 272 / 480);
  return f > 1 && f < 179;
}

Motion *motion_partner(Motion *m) { return m ? m->partner : NULL; }
