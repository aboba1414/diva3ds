#include "dsc.h"
#include "igb.h"
#include "probe.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
static Scene s;
int main(int argc, char **argv) {
  assert(argc == 2);
  assert(scene_load_pv(&s, argv[1], -7));
  Motion *intro = motion_load(argv[1], -7, &s);
  Shot start, end;
  assert(motion_camera(intro, 1, 0, &start));
  assert(motion_camera(intro, 1, 8, &end));
  assert(fabsf(start.eye[1]-59.6246f)<.01f && end.eye[1]<14.f);
  printf("ope00 camera Y %.3f -> %.3f, %u meshes PASS\n",start.eye[1],end.eye[1],s.stage_meshes);
  motion_free(intro);
  scene_free(&s);
  static Chart ch;
  static int32_t buf[65536];
  Cpk c = {0};
  assert(open_archive(&c, argv[1], 1));
  unsigned duets = 0, subclips = 0, charts = 0, cuts = 0, clips = 0,
           missing = 0;
  for (int id = 37; id <= 97; id++) {
    if (id != 37 && id != 39 && id != 40 && id != 41 && id != 53 && id != 65 &&
        id < 67)
      continue;
    assert(scene_load_pv(&s, argv[1], id));
    unsigned fields = 0;
    for (unsigned i = 0; i < s.stage_meshes; i++)
      if (s.mesh[i].field_id > fields)
        fields = s.mesh[i].field_id;
    assert(s.nv > s.stage_vertices && s.nm > s.stage_meshes);
    Motion *m = motion_load(argv[1], id, &s);
    assert(m);
    if (motion_partner(m)) {
      duets++;
      assert(s.second.end > 0);
      assert(s.face[0].count > 0 && s.face[1].count > 0);
      assert(fabsf(s.second.bones[0].origin[1]) < 6.0f);
      for (unsigned mi = s.second.split; mi < s.second.end; mi++) {
        Mesh *hm = &s.mesh[mi];
        for (unsigned k = 0; k < hm->count; k++) {
          float y = s.v[s.idx[hm->offset + k]].xyz[1];
          assert(y > 4.0f && y < 9.0f);
        }
      }
      FacePose fp[2] = {{0.5f, 2, 1}, {0.5f, 0, 8}};
      face_pose(&s, s.v, 0, fp);
      face_pose(&s, s.v, 1, fp);
    }
    Shot shot;
    int n = 0;
    for (int k = 0; k < 256; k++)
      n += motion_camera(m, k, 0, &shot);
    float out[64][12];
    int body = motion_pose(m, &s, 1, 0, out);
    printf("%d body %d cams %d\n", id, body, n);
    assert(n && body == (id != 97));
    const char *diff[] = {"easy", "normal", "hard", "extreme"};
    for (int d = 0; d < 4; d++) {
      char name[80];
      snprintf(name, sizeof name, "pv_%d_%s.dsc", id, diff[d]);
      const CpkEntry *e = cpk_find(&c, name);
      assert(e && cpk_extract(&c, e, buf, sizeof buf, NULL, 0));
      if (!e->size)
        continue;
      assert(dsc_parse(&ch, buf, e->size / 4));
      charts++;
      assert(ch.event_count < MAX_PV_EVENTS);
      if (id == 40 && d == 3) {
        PvState fs;
        dsc_state_at(&ch, 0, &fs);
        assert(fs.face[0][0].id == 1 && fs.face[0][1].id == 8);
        assert(fs.face[1][0].id == 2 || fs.face[1][0].id == 1);
        dsc_state_at(&ch, 10000000, &fs);
        assert(fs.face[0][0].id == 2 || fs.face[0][0].id == 1);
        /* Verify eyes stay predominantly open (id == 2) across the song */
        unsigned open_cnt = 0;
        for (int ms = 0; ms < 120000; ms += 500) {
          dsc_state_at(&ch, ms * 1000, &fs);
          if (fs.face[0][0].id == 2)
            open_cnt++;
        }
        assert(open_cnt > 150);
      }
      for (unsigned j = 0; j < ch.event_count; j++) {
        PvEvent ev = ch.events[j];
        if (ev.kind == EV_SUB_MOTION) {
          subclips++;
          assert(motion_pose(motion_partner(m), &s, ev.id, 0, out));
          if (!d)
            assert(motion_pose(motion_partner(m), &s, ev.id, 300, out));
        }
        if (ev.kind == EV_FIELD)
          assert(ev.id <= (fields ? fields : 1));
        if (ev.kind == EV_CAMERA) {
          cuts++;
          if (!motion_camera(m, ev.id, 0, &shot)) {
            printf("missing cam %d %d\n", id, ev.id);
            missing++;
          }
        }
        if (ev.kind == EV_MOTION) {
          clips++;
          if (!motion_pose(m, &s, ev.id, 0, out)) {
            printf("missing clip %d %d\n", id, ev.id);
            missing++;
          } else if (!d)
            motion_pose(m, &s, ev.id, 300, out);
        }
      }
    }
    if (id == 67) {
      assert(motion_camera(m, 1, 0, &shot) &&
             fabsf(shot.up[2] + .460289f) < .001f &&
             fabsf(shot.eye[0] - shot.target[0] - .199827f) < .001f);
      assert(motion_camera(m, 2, 0, &shot) &&
             fabsf(shot.eye[0] - 9.83927f) < .001f &&
             fabsf(shot.up[1] - .906643f) < .001f);
      float first[MAX_BONE][12];
      assert(motion_pose(m, &s, 1, 0, first));
      if (motion_camera(m, 2, 0, &shot))
        printf("camera2 %f %f %f %f\n", shot.eye[0], shot.eye[1], shot.eye[2],
               shot.fovy);
      if (body)
        for (int k = 0; k < 4300; k++) {
          motion_pose(m, &s, 1, k / 30.f, out);
          for (int l = 16; l <= 19; l += 3) {
            float y = out[l][7];
            for (int j = 0; j < 3; j++)
              y += out[l][4 + j] * s.bones[l].origin[j];
            assert(y > -.01f);
          }
          for (unsigned j = 0; j < s.nb; j++)
            for (int h = 0; h < 12; h++)
              assert(isfinite(out[j][h]) && fabsf(out[j][h]) < 1000);
        }
      assert(fabsf(out[0][3] - first[0][3]) > .001f);
      assert(motion_pose(m, &s, 1, 0, out) &&
             fabsf(out[0][3] - first[0][3]) < .001f);
    }
    motion_free(m);
    scene_free(&s);
  }
  printf("duets=%u subclips=%u\n", duets, subclips);
  assert(duets == 8 && subclips == 188);
  cpk_close(&c);
  printf("charts=%u cuts=%u clips=%u missing=%u\n", charts, cuts, clips,
         missing);
  assert(!missing && charts == 148 && cuts == 10848 && clips == 1324);

  assert(scene_load_pv_mod(&s,argv[1],ROOM_SCENE_BASE,"skin00_000"));
  Motion *room=motion_load(argv[1],ROOM_SCENE_BASE,&s);
  float rb[MAX_BONE][12], prev[MAX_BONE][12];
  for (unsigned i=1;i<=6;i++) {
    assert(motion_pose(room,&s,i,.1f,prev));
    assert(motion_pose(room,&s,i,.9f,rb));
    float change=0;
    for(unsigned b=0;b<s.nb;b++) for(int j=0;j<12;j++) change+=fabsf(rb[b][j]-prev[b][j]);
    assert(isfinite(change) && change>.1f);
  }
  for(int i=0;i<180;i++) assert(room_pose(room,&s,i*.5f,rb));
  puts("room: six moving clips and 90s timeline PASS");
  motion_free(room);
  scene_free(&s);
  /* Verify real PSP HOME/RESULT skeletal animations (home00_anim_body/head00)
   */
  assert(scene_load_pv(&s, argv[1], -1));
  Motion *hm = motion_load(argv[1], -1, &s);
  assert(hm);
  float hbm[MAX_BONE][12];
  for (unsigned slot = 0; slot < 3; slot++) {
    assert(motion_seq_pose(hm, &s, slot, 0.5f, hbm));
    for (unsigned j = 0; j < s.nb; j++)
      for (int h = 0; h < 12; h++)
        assert(isfinite(hbm[j][h]) && fabsf(hbm[j][h]) < 1000.f);
  }
  motion_free(hm);
  scene_free(&s);
  assert(scene_load_pv(&s, argv[1], -2));
  assert(s.title_count > 0);
  Vertex *animated = calloc(s.stage_vertices, sizeof *animated);
  assert(animated);
  title_pose(&s, animated, 1.f);
  unsigned changed = 0;
  for (unsigned j = 0; j < s.stage_vertices; j++)
    if (fabsf(animated[j].xyz[1] - s.v[j].xyz[1]) > .01f)
      changed++;
  printf("title tracks=%u animated vertices=%u\n", s.title_count, changed);
  assert(changed);
  free(animated);
  scene_free(&s);
  assert(scene_load_pv(&s, argv[1], -3));
  hm = motion_load(argv[1], -3, &s);
  assert(hm && motion_seq_pose(hm, &s, 0, 1, hbm));
  assert(motion_seq_pose(motion_partner(hm), &s, 0, 1, hbm));
  motion_free(hm);
  scene_free(&s);
  printf("home00_seq Normal/Good/Bad PASS\n");
}
