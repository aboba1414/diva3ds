#pragma once
#include "dsc.h"
#include "tex.h"
enum { ROOM_SCENE_BASE = -100, ROOM_SCENE_COUNT = 28 };
static inline bool is_room_scene(int id) {
  return id <= ROOM_SCENE_BASE && id > ROOM_SCENE_BASE - ROOM_SCENE_COUNT;
}
enum { MAX_VERT = 57344, MAX_MESH = 512, MAX_TEX = 128, MAX_BONE = 64 };
typedef struct {
  float xyz[3], uv[2];
  uint8_t color[4];
  uint8_t joints[4], weights[4];
} Vertex;
typedef struct {
  uint8_t joint[8];
  uint16_t weight[8];
} Influence;
typedef struct {
  float origin[3], inv[16];
  int parent;
  char name[32];
} Joint;
typedef struct {
  unsigned offset, count, texture, field_id, blend;
} Mesh;
typedef struct {
  Joint bones[MAX_BONE];
  unsigned nb, body_bones, first, split, end;
  uint8_t bone_map[2][26], bone_map_n[2];
} Rig;
enum {
  MORPH_FACE = 0,
  MORPH_MAYU = 1,
  MORPH_LEYE = 2,
  MORPH_REYE = 3,
  MORPH_SLOTS = 4
};
typedef struct {
  unsigned first, count, targets;
  float scale[17];
  int16_t *delta;
} MorphSlot;
typedef struct {
  struct {
    unsigned first, count;
    float *delta;
  } face[2];
  MorphSlot morph[2][MORPH_SLOTS];
  struct TitleTrack *title;
  unsigned title_count;
  struct UvTrack *uv_tracks;
  unsigned uv_count;
  bool read_title;
  char actor_module[2][16];
  Rig second;
  uint8_t bone_map[2][26], bone_map_n[2];
  Vertex v[MAX_VERT];
  Influence skin[MAX_VERT];
  uint16_t idx[MAX_VERT * 3];
  Joint bones[MAX_BONE];
  Mesh mesh[MAX_MESH];
  Texture tex[MAX_TEX];
  unsigned nv, ni, nb, nm, nt;
  unsigned stage_vertices, stage_meshes, body_meshes, body_bones;
} Scene;
bool scene_load(Scene *scene, const char *root);
bool scene_load_pv(Scene *scene, const char *root, int pv);
bool scene_load_pv_mod(Scene *scene, const char *root, int pv, const char *mod);
void title_pose(const Scene *s, Vertex *dst, float time);
void scene_free(Scene *scene);
bool igb_append(Scene *scene, const uint8_t *bytes, size_t len);
void pose_matrices(const Scene *s, float out_m[][12], float time,
                   unsigned motion_id, bool chance);
void pose(const Scene *s, Vertex *out, float time, unsigned motion_id,
          bool chance);
typedef struct Motion Motion;
typedef struct {
  float eye[3], up[3], target[3], fovy;
} Shot;
Motion *motion_load(const char *root, int pv, const Scene *scene);
void motion_free(Motion *m);
bool room_pose(Motion *m, const Scene *s, float t, float out[][12]);
bool motion_pose(Motion *m, const Scene *s, unsigned id, float t,
                 float out[][12]);
bool motion_seq_pose(Motion *m, const Scene *s, unsigned slot, float t,
                     float out[][12]);
bool motion_seq_pose_clamp(Motion *m, const Scene *s, unsigned slot, float t,
                           bool clamp, float out[][12]);
bool motion_camera(Motion *m, unsigned id, float elapsed, Shot *shot);
void mul3x4(float out[12], const float a[12], const float b[12]);

Motion *motion_partner(Motion *m);

void face_pose(const Scene *s, Vertex *dst, unsigned actor,
               const FacePose pose[2]);
void morph_apply(const Scene *s, Vertex *dst, unsigned actor, unsigned slot,
                 const float *weights);
enum { ENTRY_TRACKS=80, ENTRY_KEYS=6 };
typedef struct {
  float t, pos[3], angle[3], scale[3];
} EntryKey;
typedef struct {
  unsigned n;
  EntryKey key[ENTRY_KEYS];
} EntryTrack;
bool igb_entry_tracks(Cpk *c,EntryTrack tracks[ENTRY_TRACKS]);
bool igb_extract_tex(Cpk *c, const char *igb_name, const char *tex_substr,
                     Texture *out);
