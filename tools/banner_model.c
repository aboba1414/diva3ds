#include "igb.h"
#include <stdio.h>
#include <stdlib.h>
static Scene s;
static float bm[MAX_BONE][12];
int main(int argc, char **argv) {
  if (argc != 2 || !scene_load_pv_mod(&s, argv[1], -1, "skin00_000"))
    return 1;
  Motion *m = motion_load(argv[1], -1, &s);
  if (!m || !motion_seq_pose(m, &s, 0, .5f, bm))
    return 2;
  printf("%u %u %u\n", s.nv - s.stage_vertices, s.nm - s.stage_meshes, s.nt);
  for (unsigned i = s.stage_vertices; i < s.nv; i++) {
    const Vertex *v = &s.v[i];
    const Influence *inf = s.skin + i;
    float sum = 0, p[3] = {0};
    for (unsigned k = 0; k < 8; k++)
      if (inf->weight[k]) {
        float w = inf->weight[k];
        sum += w;
        for (int j = 0; j < 3; j++) {
          float *a = bm[inf->joint[k]] + j * 4;
          p[j] += w * (a[0] * v->xyz[0] + a[1] * v->xyz[1] + a[2] * v->xyz[2] +
                       a[3]);
        }
      }
    for (int j = 0; j < 3; j++)
      printf("%g ", sum ? p[j] / sum : v->xyz[j]);
    printf("%g %g\n", v->uv[0], v->uv[1]);
  }
  for (unsigned i = s.stage_meshes; i < s.nm; i++) {
    Mesh *mesh = &s.mesh[i];
    printf("%u %u", mesh->texture, mesh->count);
    for (unsigned j = 0; j < mesh->count; j++)
      printf(" %u", s.idx[mesh->offset + j] - s.stage_vertices);
    puts("");
  }
  for (unsigned i = 0; i < s.nt; i++) {
    Texture *t = s.tex + i;
    if (!t->pixels)
      continue;
    char filename[80];
    snprintf(filename, sizeof filename, "build/tex%u.rgba", i);
    FILE *f = fopen(filename, "wb");
    if (!f)
      return 3;
    fprintf(f, "%u %u\n", t->pw, t->ph);
    for (unsigned y = 0; y < t->ph; y++)
      for (unsigned x = 0; x < t->pw; x++) {
        uint32_t c = t->pixels[tex_offset(t->pw, x, t->ph - 1 - y)];
        for (int b = 24; b >= 0; b -= 8)
          fputc((c >> b) & 255, f);
      }
    if (fclose(f))
      return 4;
  }
  motion_free(m);
  scene_free(&s);
  return ferror(stdout);
}
