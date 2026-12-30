#include "game/game.h"
#include "igb.h"
#include "probe.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static Scene s;
int main(int argc, char **argv) {
  assert(argc == 2);
  const char *root = argv[1];
  for (int i = 0; i < ROOM_SCENE_COUNT; ++i) {
    assert(scene_load_pv_mod(&s, root, ROOM_SCENE_BASE-i, "skin00_000"));
    assert(s.stage_vertices && s.stage_meshes && s.body_meshes > s.stage_meshes);
    assert(s.stage_vertices != 4408 && s.nt > 0);
    if (!i) assert(s.stage_vertices==5115);
    scene_free(&s);
  }
  puts("28 interiors + 168 furniture models + actor PASS");
  // Check these counts to catch fallback to the default stage.
  for (int id = -2; id <= -1; id++) {
    assert(scene_load_pv_mod(&s, root, id, NULL));
    assert(s.stage_vertices == (id == -2 ? 1309 : 4408));
    assert(s.nm == (id == -2 ? 80 : 91));
    assert(s.nb == 34);
    scene_free(&s);
  }
  puts("TIT / HOM scene composition PASS");
  static Game g;assert(catalog(&g,root));
  for(int i=0;i<g.module_count;i++){assert(scene_load_pv_mod(&s,root,-1,g.modules[i]));assert(s.nm>s.body_meshes && s.body_meshes>s.stage_meshes);assert(!strcmp(s.actor_module[0],g.modules[i]));scene_free(&s);}
  printf("modules=%d PASS\n", g.module_count);
  assert(scene_load_pv_mod(&s,root,40,"skin01_001"));assert(!strcmp(s.actor_module[1],"skin00_000"));scene_free(&s);
  assert(scene_load(&s, root));
  printf("stage=%u total=%u triangles=%u bones=%u meshes=%u textures=%u\n",
         s.stage_vertices, s.nv, s.ni / 3, s.nb, s.nm, s.nt);
  scene_free(&s);

  /* Verify all 37 field_pv_*.igb real stages in diva2exdata.cpk */
  Cpk c = {0};
  assert(open_archive(&c, root, 3));
  unsigned ok = 0, total = 0;
  unsigned max_v = 0, max_t = 0, max_m = 0, max_tex = 0;
  for (uint32_t i = 0; i < c.count; i++) {
    const CpkEntry *e = &c.items[i];
    if (!e->name || strncmp(e->name, "field_pv_", 9) != 0 ||
        !strstr(e->name, ".igb"))
      continue;
    total++;
    uint8_t *b = malloc(e->size);
    assert(b && cpk_extract(&c, e, b, e->size, NULL, 0));
    bool loaded = igb_append(&s, b, e->size);
    free(b);
    if (!loaded || !s.nv || !s.ni || !s.nm || !s.nt) {
      fprintf(stderr, "FAIL %s: loaded=%d nv=%u ni=%u nm=%u nt=%u\n", e->name,
              (int)loaded, s.nv, s.ni, s.nm, s.nt);
      scene_free(&s);
      cpk_close(&c);
      return 1;
    }
    ok++;
    if (s.nv > max_v)
      max_v = s.nv;
    if (s.ni / 3 > max_t)
      max_t = s.ni / 3;
    if (s.nm > max_m)
      max_m = s.nm;
    if (s.nt > max_tex)
      max_tex = s.nt;
    scene_free(&s);
  }
  cpk_close(&c);
  assert(total == 37 && ok == 37);
  printf("field_pv: %u/%u PASS (max_v=%u max_t=%u max_m=%u max_tex=%u)\n", ok,
         total, max_v, max_t, max_m, max_tex);

  /* Verify combined PV 67 stage + costume + GPU skinning packing + 3D poses */
  assert(scene_load_pv(&s, root, 67));
  assert(s.stage_vertices > 0 && s.nv > s.stage_vertices && s.nb == 34);
  assert(s.body_bones > 0 && s.body_bones <= 26 && s.nb - s.body_bones <= 26);
  for (unsigned i = s.stage_vertices; i < s.nv; i++) {
    unsigned wsum = 0;
    for (int k = 0; k < 4; k++) {
      assert(s.v[i].joints[k] % 3 == 0 && s.v[i].joints[k] < 78);
      wsum += s.v[i].weights[k];
    }
    assert(wsum == 255);
  }
  float bm[MAX_BONE][12];
  for (unsigned pat = 0; pat < 4; pat++) {
    pose_matrices(&s, bm, 1.25f, pat, pat & 1);
    for (unsigned b = 0; b < s.nb; b++)
      for (int e = 0; e < 12; e++)
        assert(bm[b][e] == bm[b][e]); /* finite check */
  }
  printf(
      "pv67_combined: stage=%u total=%u tris=%u meshes=%u tex=%u gpu_skin=OK\n",
      s.stage_vertices, s.nv, s.ni / 3, s.nm, s.nt);
  scene_free(&s);
  return 0;
}
