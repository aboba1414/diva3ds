#include "igb.h"
#include <math.h>
#include <string.h>
// Full 3D hierarchical bone matrices (3x4 row-major affine) evaluated at audio
// clock.
void mul3x4(float out[12], const float a[12], const float b[12]) {
  for (int r = 0; r < 3; r++) {
    out[r * 4 + 0] =
        a[r * 4 + 0] * b[0] + a[r * 4 + 1] * b[4] + a[r * 4 + 2] * b[8];
    out[r * 4 + 1] =
        a[r * 4 + 0] * b[1] + a[r * 4 + 1] * b[5] + a[r * 4 + 2] * b[9];
    out[r * 4 + 2] =
        a[r * 4 + 0] * b[2] + a[r * 4 + 1] * b[6] + a[r * 4 + 2] * b[10];
    out[r * 4 + 3] = a[r * 4 + 0] * b[3] + a[r * 4 + 1] * b[7] +
                     a[r * 4 + 2] * b[11] + a[r * 4 + 3];
  }
}
static void rot_xyz_pivot(float m[12], const float o[3], float rx, float ry,
                          float rz, float dy) {
  float cx = cosf(rx), sx = sinf(rx);
  float cy = cosf(ry), sy = sinf(ry);
  float cz = cosf(rz), sz = sinf(rz);
  /* R = Rz * Ry * Rx */
  float r00 = cz * cy, r01 = cz * sy * sx - sz * cx,
        r02 = cz * sy * cx + sz * sx;
  float r10 = sz * cy, r11 = sz * sy * sx + cz * cx,
        r12 = sz * sy * cx - cz * sx;
  float r20 = -sy, r21 = cy * sx, r22 = cy * cx;
  m[0] = r00;
  m[1] = r01;
  m[2] = r02;
  m[3] = o[0] - (r00 * o[0] + r01 * o[1] + r02 * o[2]);
  m[4] = r10;
  m[5] = r11;
  m[6] = r12;
  m[7] = o[1] + dy - (r10 * o[0] + r11 * o[1] + r12 * o[2]);
  m[8] = r20;
  m[9] = r21;
  m[10] = r22;
  m[11] = o[2] - (r20 * o[0] + r21 * o[1] + r22 * o[2]);
}
void pose_matrices(const Scene *s, float out_m[][12], float time,
                   unsigned motion_id, bool chance) {
  static const float ident[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
  int head = -1;
  float tempo = chance ? 1.25f : 1.0f;
  float t = time * tempo;
  float sway = sinf(t * 3.0f), beat = sinf(t * 6.0f), half = sinf(t * 1.5f),
        bounce = (chance ? 0.14f : 0.08f) * fabsf(beat);
  unsigned pat = motion_id % 4u;
  for (unsigned i = 0; i < s->nb; i++) {
    const Joint *j = s->bones + i;
    int parent = j->parent;
    if (!strcmp(j->name, "head"))
      head = (int)i;
    if (!strcmp(j->name, "head_o") && head >= 0)
      parent = head;
    const float *pm = parent < 0 ? ident : out_m[parent];
    float rx = 0.0f, ry = 0.0f, rz = 0.0f, dy = 0.0f;
    float side = (j->name[0] == 'L') ? 1.0f : -1.0f;
    if (!strcmp(j->name, "spine00")) {
      rz = (pat == 1 ? 0.10f : pat == 2 ? 0.06f : 0.08f) * sway;
      ry = (pat == 2 ? 0.18f : 0.10f) * half;
      dy = bounce;
    } else if (!strcmp(j->name, "neck")) {
      rz = (pat == 2 ? -0.16f : -0.12f) * sway;
      rx = (pat == 3 ? 0.10f : 0.06f) * beat;
      ry = -0.08f * half;
    } else if (strstr(j->name, "longhair")) {
      float ph = t * 3.2f - (i % 3) * 0.5f;
      rz = (chance ? 0.12f : 0.08f) * sinf(ph);
      rx = (chance ? 0.09f : 0.06f) * cosf(ph * 0.8f);
    } else if (strstr(j->name, "shouler")) {
      if (pat == 0) {
        rz = side * (0.20f + 0.50f * beat);
        rx = 0.18f * sway;
      } else if (pat == 1) {
        rz = 0.42f + 0.40f * sway * side;
        ry = side * 0.16f * beat;
      } else if (pat == 2) {
        rz = side * (0.50f + 0.34f * sinf(t * 4.5f));
        rx = side * 0.20f * cosf(t * 4.5f);
      } else {
        rz = side * (0.28f + 0.62f * fabsf(beat));
        rx = 0.14f * half;
      }
    } else if (strstr(j->name, "ellbow")) {
      if (pat == 0)
        rz = side * (0.28f + 0.30f * sway);
      else if (pat == 1)
        rz = side * (0.52f + 0.26f * beat);
      else if (pat == 2)
        rz = side * (0.20f + 0.38f * cosf(t * 4.5f));
      else
        rz = side * (0.42f + 0.25f * half);
      rx = 0.15f * fabsf(sway);
    }
    if (motion_id >= UINT32_MAX - 3u) {
      rx = ry = rz = dy = 0;
      if (motion_id == UINT32_MAX) {
        /* POSE_MENU: relaxed hip-tilt & lowered arms matching PSP HOME/SELECT */
        if (!strcmp(j->name, "spine00")) {
          rz = 0.06f + 0.02f * half;
          dy = 0.02f * sway;
        } else if (!strcmp(j->name, "neck")) {
          rz = -0.09f + 0.035f * half;
          ry = 0.06f * sway;
        } else if (strstr(j->name, "shouler")) {
          rz = -side * (1.12f + 0.03f * half);
          rx = 0.06f;
        } else if (strstr(j->name, "ellbow")) {
          rx = -0.14f;
        } else if (strstr(j->name, "longhair")) {
          rz = 0.045f * half;
        }
      } else if (motion_id == UINT32_MAX - 1u) {
        /* POSE_TITLE: mint silhouette waving right hand upward */
        if (!strcmp(j->name, "spine00")) {
          rz = -0.05f;
          dy = 0.02f * sway;
        } else if (!strcmp(j->name, "neck")) {
          rz = 0.08f + 0.03f * half;
        } else if (!strcmp(j->name, "L_shouler")) {
          rz = -1.08f;
          rx = 0.05f;
        } else if (!strcmp(j->name, "R_shouler")) {
          rz = -0.45f + 0.14f * sinf(t * 2.4f);
          rx = -0.15f;
        } else if (!strcmp(j->name, "R_ellbow")) {
          rz = -0.35f;
        } else if (strstr(j->name, "longhair")) {
          rz = 0.05f * sinf(t * 1.8f);
        }
      } else if (motion_id == UINT32_MAX - 2u) {
        /* POSE_WIN: upbeat victory bounce & cheerful raised arms */
        if (!strcmp(j->name, "spine00")) {
          dy = 0.10f * fabsf(beat);
          rz = 0.06f * sway;
        } else if (!strcmp(j->name, "neck")) {
          rz = -0.08f * sway;
          rx = -0.06f * fabsf(beat);
        } else if (strstr(j->name, "shouler")) {
          rz = -side * (0.35f + 0.20f * fabsf(beat));
        } else if (strstr(j->name, "ellbow")) {
          rx = -0.28f;
        } else if (strstr(j->name, "longhair")) {
          rz = 0.09f * sway;
        }
      } else {
        /* POSE_LOSE: slumped kneeling defeat pose for MISS x TAKE */
        if (!strcmp(j->name, "spine00")) {
          dy = -1.35f;
          rx = 0.42f + 0.03f * sinf(t * 1.4f);
        } else if (!strcmp(j->name, "neck")) {
          rx = 0.52f + 0.04f * sinf(t * 1.4f);
        } else if (strstr(j->name, "shouler")) {
          rz = -side * 1.25f;
          rx = 0.25f;
        } else if (strstr(j->name, "ellbow")) {
          rx = -0.35f;
        } else if (strstr(j->name, "longhair")) {
          rx = 0.22f;
        }
      }
    }
    float loc[12];
    rot_xyz_pivot(loc, j->origin, rx, ry, rz, dy);
    mul3x4(out_m[i], pm, loc);
  }
}
void pose(const Scene *s, Vertex *out, float time, unsigned motion_id,
          bool chance) {
  float bm[MAX_BONE][12];
  pose_matrices(s, bm, time, motion_id, chance);
  for (unsigned i = s->stage_vertices; i < s->nv; i++) {
    const Influence *inf = s->skin + i;
    float x = s->v[i].xyz[0], y = s->v[i].xyz[1], z = s->v[i].xyz[2];
    float ax = 0, ay = 0, az = 0, sum = 0;
    for (int k = 0; k < 8; k++)
      if (inf->weight[k]) {
        const float *m = bm[inf->joint[k]];
        float w = inf->weight[k];
        ax += w * (m[0] * x + m[1] * y + m[2] * z + m[3]);
        ay += w * (m[4] * x + m[5] * y + m[6] * z + m[7]);
        az += w * (m[8] * x + m[9] * y + m[10] * z + m[11]);
        sum += w;
      }
    if (sum) {
      out[i].xyz[0] = ax / sum;
      out[i].xyz[1] = ay / sum;
      out[i].xyz[2] = az / sum;
    }
  }
}
