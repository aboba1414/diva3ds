#include "game/game.h"
#include "render_3d.h"
#include "art.h"
#include "ui.h"
#include "hud_pack.h"
#include "igb.h"
#include "probe.h"
#include "tex.h"
#include <3ds.h>
#include <citro3d.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
extern const u8 shader_start[], shader_end[];
extern const u8 shader_skin_start[], shader_skin_end[];
static Scene *scene;
static C3D_Tex textures[MAX_TEX], hud, result_panel;
static C3D_RenderTarget *screen, *right_eye;
static unsigned graphics;
static float stereo_level(void) {
  static bool active;
  float v = graphics==VIDEO_STEREO && right_eye ? osGet3DSliderState() : 0.f;
  active = v > (active ? .004f : .015f);
  return active ? v : 0.f;
}
static void set_stereo(bool on) {
  if (gfxIs3D() != on)
    gfxSet3D(on);
}
static DVLB_s *binary, *skin_binary;
static shaderProgram_s program, skin_program;
static int loc, skin_mvp_loc, skin_bones_loc;
extern uint8_t hit_alpha[400 * 240];
extern uint8_t ui_alpha[400 * 240];
extern bool ui_alpha_mode;
static float last_morph_w[2][MORPH_SLOTS][17];
static bool last_morph_valid[2][MORPH_SLOTS];
static Vertex *vbo;
static u16 *indices;
static unsigned created;
static Motion *clip;
static int current_pv = -1, pose_kind, overlay_mode, fade_alpha;
static bool fade_is_white = true;
static unsigned result_rank = 0;
static float home_yaw_deg = 0.0f, home_zoom = 0.0f;
static bool char_hidden = false;
void renderer_set_hide_char(bool hide) { char_hidden = hide; }
static char current_mod[16];
static bool initialized, linked, skin_linked, result_ok, use_o3ds_tex;
static C3D_AttrInfo attr_static, attr_skin;
static C3D_BufInfo buf_static, buf_skin;
static void use_static_pipeline(void) {
  C3D_SetAttrInfo(&attr_static);
  C3D_SetBufInfo(&buf_static);
  C3D_BindProgram(&program);
}
static void use_skin_pipeline(void) {
  C3D_SetAttrInfo(&attr_skin);
  C3D_SetBufInfo(&buf_skin);
  C3D_BindProgram(&skin_program);
}
void renderer_set_pose(int kind) { pose_kind = kind; }
void renderer_set_overlay_mode(int mode) { overlay_mode = mode; }
void renderer_set_fade(int alpha255, bool white) {
  fade_alpha = alpha255;
  fade_is_white = white;
}
void renderer_set_result_rank(unsigned rank) { result_rank = rank; }
static float room_pitch, room_focus_x, room_focus_z;
static bool room_auto, room_fixed, room_focus_set;
void renderer_room_camera(float pitch, bool automatic, bool locked) {
  room_pitch=pitch;
  room_auto=automatic;
  room_fixed=locked;
}
void renderer_set_home_cam(float yaw_deg, float zoom) {
  home_yaw_deg = yaw_deg;
  home_zoom = zoom < -1.0f ? -1.0f : zoom > 1.0f ? 1.0f : zoom;
}
#define WHITE {255, 255, 255, 255}
#define NO_SKIN {0, 0, 0, 0}, {255, 0, 0, 0}
#define EXTRA_VERTS 16
// One dynamic strip per PSP cylinder and four batches of textured quads.
// Both eyes share the same vertex data; build once after C3D_FrameBegin.
enum { RING_SEG=48, RING_VERT=2*(RING_SEG+1), ENTRY_CAP=3*RING_VERT+6*(3+1+30+4) };
static C3D_Tex entry_tex[5];
static unsigned entry_ms, entry_end[4];
static bool entry_ready;
void renderer_set_entry(unsigned ms) { entry_ms=ms; }

static void entry_init(void) {
  if (entry_sample(0,1.5f).t<1.49f) return;
  for (unsigned i=0;i<5;i++) {
    const Texture *src=art_entry_layer(i);
    if (i<4 && (!src || !src->pixels)) return;
    unsigned w=src?src->pw:8,h=src?src->ph:8;
    C3D_Tex *tex=entry_tex+i;
    if (!C3D_TexInit(tex,w,h,GPU_RGBA8)) return;
    if (src) memcpy(tex->data,src->pixels,w*h*4);
    else memset(tex->data,255,w*h*4);
    GSPGPU_FlushDataCache(tex->data,w*h*4);
    C3D_TexSetFilter(tex,GPU_LINEAR,GPU_LINEAR);
    unsigned wrap=i<2?GPU_REPEAT:GPU_CLAMP_TO_EDGE;
    C3D_TexSetWrap(tex,wrap,wrap);
  }
  entry_ready=true;
}

static Vertex *entry_quad(Vertex *dst,float l,float top,float r,float b,
                          float u0,float v0,float u1,float v1,u32 color) {
  static const unsigned corners[6]={0,1,2,2,1,3};
  for (unsigned i=0;i<6;i++) {
    unsigned c=corners[i];
    *dst=(Vertex){{c&1?r:l,c&2?b:top,0},{c&1?u1:u0,c&2?v1:v0},WHITE,NO_SKIN};
    memcpy(dst->color,&color,4);
    dst++;
  }
  return dst;
}
static void build_entry(float t) {
  Vertex *first=vbo+scene->nv+EXTRA_VERTS,*p=first;
  for (unsigned id=0;id<3;id++) {
    EntryKey k=entry_sample(id,t);
    float rad=.01745329252f;
    float cx=cosf(k.angle[0]*rad),sx=sinf(k.angle[0]*rad);
    float cy=cosf(k.angle[1]*rad),sy=sinf(k.angle[1]*rad);
    float cz=cosf(k.angle[2]*rad),sz=sinf(k.angle[2]*rad);
    float ux=cz*cy,uy=sz*cy,uz=-sy;
    float vx=cz*sy*sx-sz*cx,vy=sz*sy*sx+cz*cx,vz=cy*sx;
    float wx=cz*sy*cx+sz*sx,wy=sz*sy*cx-cz*sx,wz=cy*cx;
    float a=k.scale[0],b=0,scroll=entry_sample(75+id,t).pos[0];
    for (unsigned i=0;i<=RING_SEG;i++) {
      for (int side=0;side<2;side++) {
        float h=side?k.scale[1]:-k.scale[1];
        float z=a*uz+b*wz+h*vz;
        float s=1420.f/(41.29f-z);
        float x=200+s*(a*ux+b*wx+h*vx),y=120-s*(a*uy+b*wy+h*vy);
        *p=(Vertex){{x,y,0},{6.f*i/RING_SEG+scroll,side},WHITE,NO_SKIN};
        p->color[3]=z<0?138:255;
        p++;
      }
      // One angular step, 2*pi/48.
      float next=a*.991444861f-b*.130526192f;
      b=b*.991444861f+a*.130526192f;
      a=next;
    }
  }
  for (int i=0;i<3;i++) {
    int x=i==0?22:i==1?64:289;
    float y=entry_sample(i?78:74,t).pos[1];
    p=entry_quad(p,x,21,x+89,224,0,1+y,1,y,i==1?0x80ffffff:0x42ffffff);
  }
  entry_end[0]=p-first;
  float half=32*entry_sample(45,t).scale[0];
  if (half>0)
    p=entry_quad(p,92-half,80-half,92+half,80+half,0,1,1,0,0xc0ffffff);
  entry_end[1]=p-first;
  for (unsigned i=44;i<74;i++) {
    if (i==45 || i==47) continue;
    EntryKey v=entry_sample(i,t);
    float s=1420.f/(41.29f-v.pos[2]);
    float size=s*v.scale[0]*(i>=67?.55f:.32f);
    if (size<.5f) continue;
    float x=200+v.pos[0]*s,y=120-(v.pos[1]-4.69f)*s;
    p=entry_quad(p,x-size,y-size,x+size,y+size,0,0,1,1,0xe0ffff68);
  }
  entry_end[2]=p-first;
  EntryKey light=entry_sample(43,t);
  float rx=light.scale[0]*26,ry=light.scale[2]*34;
  for (int x=-1;x<=1;x+=2)
    for (int y=-1;y<=1;y+=2)
      p=entry_quad(p,200,120,200+x*fminf(rx,200),120+y*fminf(ry,101),1,1,1-fminf(rx,200)/rx,1-fminf(ry,101)/ry,0xffffffff);
  entry_end[3]=p-first;
  GSPGPU_FlushDataCache(first,(p-first)*sizeof(Vertex));
}

static void draw_entry(void) {
  unsigned base=scene->nv+EXTRA_VERTS;
  C3D_AlphaTest(false,GPU_ALWAYS,0);
  C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE,GPU_ONE,GPU_ZERO);
  C3D_TexBind(0,entry_tex+1);
  for (unsigned i=0;i<3;i++)
    C3D_DrawArrays(GPU_TRIANGLE_STRIP,base+i*RING_VERT,RING_VERT);
  unsigned start=3*RING_VERT;
  static const unsigned tex[]={0,3,4,2};
  for (unsigned i=0;i<4;i++) {
    if (entry_end[i]>start) {
      C3D_TexBind(0,entry_tex+tex[i]);
      C3D_DrawArrays(GPU_TRIANGLES,base+start,entry_end[i]-start);
    }
    start=entry_end[i];
  }
  C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,
                 GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA);
  C3D_AlphaTest(true,GPU_GREATER,16);
}

static const Vertex quad[] = {
    {{0, 0, 0}, {0, 1}, WHITE, NO_SKIN},
    {{400, 0, 0}, {400.f / 512, 1}, WHITE, NO_SKIN},
    {{0, 240, 0}, {0, 16.f / 256}, WHITE, NO_SKIN},
    {{400, 240, 0}, {400.f / 512, 16.f / 256}, WHITE, NO_SKIN}};
static const Vertex quad_res[] = {
    {{0, 0, 0}, {0, 0}, WHITE, NO_SKIN},
    {{400, 0, 0}, {480.f / 512, 0}, WHITE, NO_SKIN},
    {{0, 225.88f, 0}, {0, 1}, WHITE, NO_SKIN},
    {{400, 225.88f, 0}, {480.f / 512, 1}, WHITE, NO_SKIN}};
static const Vertex quad_dim[] = {
    {{0, 0, 0}, {0, 0}, {0, 0, 0, 196}, NO_SKIN},
    {{400, 0, 0}, {0, 0}, {0, 0, 0, 196}, NO_SKIN},
    {{0, 240, 0}, {0, 0}, {0, 0, 0, 196}, NO_SKIN},
    {{400, 240, 0}, {0, 0}, {0, 0, 0, 196}, NO_SKIN}};
static void build_extras(Vertex *dst) {
  memcpy(dst + 0, quad, sizeof quad);
  memcpy(dst + 4, quad_res, sizeof quad_res);
  memcpy(dst + 8, quad_dim, sizeof quad_dim);
  memcpy(dst + 12, quad_dim, sizeof quad_dim);
}
static void release_scene_gpu(void) {
  motion_free(clip);
  clip = NULL;

  while (created)
    C3D_TexDelete(textures + --created);
  if (vbo) {
    linearFree(vbo);
    vbo = NULL;
  }
  if (indices) {
    linearFree(indices);
    indices = NULL;
  }
  if (scene) {
    scene_free(scene);
    memset(scene, 0, sizeof *scene);
  }
  current_pv = -1;
  current_mod[0] = '\0';
}
static void upload_bones_mapped(unsigned base, const uint8_t *map,
                                unsigned count, const float bm[][12]) {
  if (count > 26u)
    count = 26u;
  for (unsigned i = 0; i < count; i++) {
    const float *m = bm[base + map[i]];
    int u = skin_bones_loc + (int)(i * 3u);
    C3D_FVUnifSet(GPU_VERTEX_SHADER, u + 0, m[0], m[1], m[2], m[3]);
    C3D_FVUnifSet(GPU_VERTEX_SHADER, u + 1, m[4], m[5], m[6], m[7]);
    C3D_FVUnifSet(GPU_VERTEX_SHADER, u + 2, m[8], m[9], m[10], m[11]);
  }
}
// Combine adjacent runs only inside the same draw pass and bone palette.
static unsigned draw_count[MAX_MESH];
static void group_meshes(const Scene *s) {
  for (unsigned i = s->nm; i-- > 0;) {
    const Mesh *m = &s->mesh[i];
    unsigned next = i + 1;
    draw_count[i] = m->count;
    if (next == s->nm || next == s->stage_meshes || next == s->body_meshes ||
        next == s->second.first || next == s->second.split || next == s->second.end)
      continue;
    const Mesh *n = &s->mesh[next];
    if (m->offset + m->count == n->offset && m->texture == n->texture &&
        m->field_id == n->field_id && m->blend == n->blend &&
        m->count % 3 == 0 && m->count + draw_count[next] <= 65535u) {
      draw_count[i] += draw_count[next];
      draw_count[next] = 0;
    }
  }
}
const char *renderer_module(void) {
  return scene && scene->actor_module[0][0] ? scene->actor_module[0] : NULL;
}
bool renderer_set_pv(const char *root, int pv, const char *mod, FILE *log) {
  if (!initialized)
    return false;
  const char *mkey = mod ? mod : "";
  if (current_pv == pv && !strcmp(current_mod, mkey) && scene && vbo && indices)
    return true;
  // FrameSync only waits for VBlank. A blocking begin drains the prior GX
  // queue before any scene storage is returned to the linear allocator.
  if (vbo || indices || created) {
    if (!C3D_FrameBegin(0))
      return false;
    C3D_FrameEnd(0);
  }
  release_scene_gpu();
  memset(last_morph_valid, 0, sizeof last_morph_valid);
  if (!scene)
    scene = calloc(1, sizeof *scene);
  if (!scene || !scene_load_pv_mod(scene, root, pv, mod))
    goto fail;
  if (log) {
    fprintf(log, "actors=%s,%s secondary_meshes=%u\n", scene->actor_module[0],
            scene->actor_module[1],
            scene->second.end ? scene->second.end - scene->second.first : 0);
    fprintf(log,
            "pv_scene=%d mod=%s vertices=%u triangles=%u meshes=%u joints=%u "
            "body_b=%u textures=%u\n",
            pv, mkey[0] ? mkey : "auto", scene->nv, scene->ni / 3, scene->nm,
            scene->nb, scene->body_bones, scene->nt);
    fflush(log);
  }
  vbo = linearAlloc((scene->nv + EXTRA_VERTS + (pv==-1?ENTRY_CAP:0)) * sizeof *vbo);
  indices = linearAlloc(scene->ni * 2);
  if (!vbo || !indices)
    goto fail;
  memcpy(vbo, scene->v, scene->nv * sizeof *vbo);
  build_extras(vbo + scene->nv);
  group_meshes(scene);
  memcpy(indices, scene->idx, scene->ni * 2);
  GSPGPU_FlushDataCache(vbo, (scene->nv + EXTRA_VERTS) * sizeof *vbo);
  if (scene->ni)
    GSPGPU_FlushDataCache(indices, scene->ni * 2);
  for (unsigned i = 0; i < scene->nt; i++) {
    Texture *t = scene->tex + i;
    bool rgba4 = use_o3ds_tex;
    if (!rgba4 && !C3D_TexInit(textures + i, t->w, t->h, GPU_RGBA8))
      rgba4 = true;
    if (rgba4) {
      if (!C3D_TexInit(textures + i, t->w, t->h, GPU_RGBA4))
        goto fail;
      created++;
      size_t count = (size_t)t->w * t->h;
      u16 *dst = (u16 *)textures[i].data;
      for (size_t k = 0; k < count; k++) {
        uint32_t p = t->pixels[k];
        dst[k] = (u16)(((p >> 16) & 0xF000u) | ((p >> 12) & 0x0F00u) |
                       ((p >> 8) & 0x00F0u) | ((p >> 4) & 0x000Fu));
      }
      GSPGPU_FlushDataCache(dst, count * 2);
    } else {
      created++;
      memcpy(textures[i].data, t->pixels, (size_t)t->w * t->h * 4);
      GSPGPU_FlushDataCache(textures[i].data, (size_t)t->w * t->h * 4);
    }
    tex_free(t);
    C3D_TexSetFilter(textures + i, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(textures + i, GPU_REPEAT, GPU_REPEAT);
  }
  BufInfo_Init(&buf_static);
  BufInfo_Add(&buf_static, vbo, sizeof(Vertex), 5, 0x43210);
  BufInfo_Init(&buf_skin);
  BufInfo_Add(&buf_skin, vbo, sizeof(Vertex), 5, 0x43210);
  C3D_SetAttrInfo(&attr_static);
  C3D_SetBufInfo(&buf_static);
  room_focus_set=false;
  current_pv = pv;
  if (pv != 0)
    clip = motion_load(root, pv, scene);
  snprintf(current_mod, sizeof current_mod, "%s", mkey);
  if (log) {
    fprintf(log, "linear_free=%u o3ds_tex=%d\n", (unsigned)linearSpaceFree(),
            (int)use_o3ds_tex);
    fflush(log);
  }
  return true;
fail:
  release_scene_gpu();
  return false;
}
static void link_screen(bool quality) {
  C3D_RenderTargetSetOutput(screen, GFX_TOP, GFX_LEFT,
                            GX_TRANSFER_FLIP_VERT(0) |
                                GX_TRANSFER_OUT_TILED(0) |
                                GX_TRANSFER_RAW_COPY(0) |
                                GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
                                GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) |
                                GX_TRANSFER_SCALING(quality ? GX_TRANSFER_SCALE_XY : GX_TRANSFER_SCALE_NO));
}

bool renderer_video(unsigned preset) {
  if (!initialized || !screen || preset>=VIDEO_COUNT ||
      (preset==VIDEO_STEREO && !right_eye)) return false;
  if (graphics==preset) return true;
  bool quality=preset==VIDEO_QUALITY;
  // Drain the previous transfer before switching the top LCD output.
  if (!C3D_FrameBegin(0)) return false;
  C3D_FrameEnd(0);
  if (quality != (graphics==VIDEO_QUALITY)) {
    C3D_RenderTarget *next=C3D_RenderTargetCreate(quality?480:240,quality?800:400,
        GPU_RB_RGBA8,GPU_RB_DEPTH24_STENCIL8);
    if (!next) return false;
    set_stereo(false);

    C3D_RenderTargetDelete(screen);
    screen=next;
    link_screen(quality);
  }
  graphics=preset;
  set_stereo(stereo_level()>0.f);
  return true;
}

bool renderer_open(const char *root, FILE *log) {
#ifdef OLD3DS
  use_o3ds_tex = true;
#else
  bool is_n3ds = false;
  APT_CheckNew3DS(&is_n3ds);
  use_o3ds_tex = !is_n3ds;
#endif
  bool stereo_requested = access("sdmc:/diva3ds/no_stereo", F_OK) != 0;
  initialized = C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * (stereo_requested ? 2 : 1));
  if (!initialized)
    goto fail;
  screen =
      C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
  if (!screen)
    goto fail;
  link_screen(false);
  // The slider controls rendering. no_stereo also saves the second target allocation.
  if (stereo_requested) {
    right_eye =
        C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    if (right_eye) {
      C3D_RenderTargetSetOutput(
          right_eye, GFX_TOP, GFX_RIGHT,
          GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) |
              GX_TRANSFER_RAW_COPY(0) |
              GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
              GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) |
              GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
    }
  }
  binary = DVLB_ParseFile((u32 *)shader_start, shader_end - shader_start);
  if (!binary)
    goto fail;
  shaderProgramInit(&program);
  linked = true;
  if (R_FAILED(shaderProgramSetVsh(&program, &binary->DVLE[0])))
    goto fail;
  loc = shaderInstanceGetUniformLocation(program.vertexShader, "mvp");
  if (loc < 0)
    goto fail;
  skin_binary = DVLB_ParseFile((u32 *)shader_skin_start,
                               shader_skin_end - shader_skin_start);
  if (!skin_binary)
    goto fail;
  shaderProgramInit(&skin_program);
  skin_linked = true;
  if (R_FAILED(shaderProgramSetVsh(&skin_program, &skin_binary->DVLE[0])))
    goto fail;
  skin_mvp_loc =
      shaderInstanceGetUniformLocation(skin_program.vertexShader, "mvp");
  skin_bones_loc =
      shaderInstanceGetUniformLocation(skin_program.vertexShader, "bones");
  if (skin_mvp_loc < 0 || skin_bones_loc < 0)
    goto fail;
  if (!C3D_TexInit(&hud, 512, 256, GPU_RGBA8))
    goto fail;
  memset(hud.data, 0, 512 * 256 * 4);
  GSPGPU_FlushDataCache(hud.data, 512 * 256 * 4);
  entry_init();
  C3D_TexSetFilter(&hud, GPU_NEAREST, GPU_NEAREST);
  C3D_TexSetWrap(&hud, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
  {
    Cpk c = {0};
    Texture t = {0};
    if (open_archive(&c, root, 3)) {
      if (tex_open(&t, &c, "result_win_nm.png") && t.pw == 512 && t.ph == 256) {
        if (C3D_TexInit(&result_panel, 512, 256, GPU_RGBA8)) {
          memcpy(result_panel.data, t.pixels, 512 * 256 * 4);
          GSPGPU_FlushDataCache(result_panel.data, 512 * 256 * 4);
          C3D_TexSetFilter(&result_panel, GPU_LINEAR, GPU_LINEAR);
          result_ok = true;
        }
      }
      tex_free(&t);
      cpk_close(&c);
    }
  }
  AttrInfo_Init(&attr_static);
  AttrInfo_AddLoader(&attr_static, 0, GPU_FLOAT, 3);
  AttrInfo_AddLoader(&attr_static, 1, GPU_FLOAT, 2);
  AttrInfo_AddLoader(&attr_static, 2, GPU_UNSIGNED_BYTE, 4);
  AttrInfo_AddLoader(&attr_static, 3, GPU_UNSIGNED_BYTE, 4);
  AttrInfo_AddLoader(&attr_static, 4, GPU_UNSIGNED_BYTE, 4);
  AttrInfo_Init(&attr_skin);
  AttrInfo_AddLoader(&attr_skin, 0, GPU_FLOAT, 3);
  AttrInfo_AddLoader(&attr_skin, 1, GPU_FLOAT, 2);
  AttrInfo_AddLoader(&attr_skin, 2, GPU_UNSIGNED_BYTE, 4);
  AttrInfo_AddLoader(&attr_skin, 3, GPU_UNSIGNED_BYTE, 4);
  AttrInfo_AddLoader(&attr_skin, 4, GPU_UNSIGNED_BYTE, 4);
  C3D_SetAttrInfo(&attr_static);
  C3D_CullFace(GPU_CULL_NONE);
  C3D_TexEnv *env = C3D_GetTexEnv(0);
  C3D_TexEnvInit(env);
  C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
  C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
  C3D_AlphaTest(true, GPU_GREATER, 16);
  C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
                 GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA,
                 GPU_ONE_MINUS_SRC_ALPHA);
  if (!renderer_set_pv(root, -2, NULL, log))
    goto fail;
  return true;
fail:
  renderer_close();
  return false;
}
bool renderer_draw(float time, const PvState *pv, uint16_t *overlay,
                   int dirty) {
  if (!scene || !vbo || !indices)
    return false;
  unsigned cam = pv ? (pv->camera % 6u) : 0u;
  unsigned motion = pv ? pv->motion : UINT32_MAX;
  if (!pv && pose_kind == 1)
    motion = UINT32_MAX - 1u;
  else if (!pv && pose_kind == 2)
    motion = UINT32_MAX - 2u;
  else if (!pv && pose_kind == 3)
    motion = UINT32_MAX - 3u;
  bool chance = pv ? pv->chance : false;
  float bm[MAX_BONE][12];
  static float partner[MAX_BONE][12];
  bool posed = false;
  bool is_title = (!pv && current_pv <= -2 && current_pv >= -6);
  bool in_room = !pv && is_room_scene(current_pv);
  bool is_res = (!pv && (current_pv == -10 || current_pv == -11));
  if (in_room) {
    posed=room_pose(clip,scene,time,bm);
    if (posed && (!room_fixed || !room_focus_set)) {
      const float *o=scene->bones[0].origin;
      float x=bm[0][3], z=bm[0][11];
      for (int i=0;i<3;i++) { x+=bm[0][i]*o[i]; z+=bm[0][8+i]*o[i]; }
      room_focus_x=fmaxf(-7.f,fminf(7.f,x));
      room_focus_z=fmaxf(-5.f,fminf(5.f,z));
      room_focus_set=true;
    }
  } else if (!pv && clip && (is_title || is_res || pose_kind != 1)) {
    unsigned slot = is_title         ? 0u
                    : is_res         ? (result_rank <= 5u ? result_rank : 0u)
                    : pose_kind == 2 ? 1u
                    : pose_kind == 3 ? 2u
                                     : 0u;
    posed = motion_seq_pose_clamp(clip, scene, slot, time, is_res, bm);
  } else if (pv) {
    posed = motion_pose(clip, scene, motion,
                        time - pv->motion_start_us * .000001f, bm);
  }
  if (!posed)
    pose_matrices(scene, bm, time, motion, chance);
  bool partner_ready = false;
  if (scene->second.end) {
    if (is_title)
      partner_ready =
          motion_seq_pose(motion_partner(clip), scene, 0, time, partner);
    else if (pv && !pv->sub_hidden)
      partner_ready = motion_pose(motion_partner(clip), scene, pv->sub_motion,
                                  time - pv->sub_start_us * .000001f, partner);
  }
  if (!C3D_FrameBegin(C3D_FRAME_NONBLOCK))
    return false;
  float stereo = stereo_level();
  set_stereo(stereo > 0.f);
  /* Flush dynamic VBO / HUD buffers before GPU frame begin */
  if ((is_title || current_pv == -7 || current_pv == -1 || current_pv == -10) &&
      (scene->title_count || scene->uv_count)) {
    title_pose(scene, vbo, time);
    if (scene->stage_vertices)
      GSPGPU_FlushDataCache(vbo, scene->stage_vertices * sizeof(Vertex));
  }
  if (pv)
    for (unsigned a = 0; a < 2; a++)
      for (unsigned sl = 0; sl < MORPH_SLOTS; sl++) {
        const MorphSlot *ms = &scene->morph[a][sl];
        if (!ms->delta || !ms->count)
          continue;
        const float *ws = sl == MORPH_FACE   ? pv->face_w[a]
                          : sl == MORPH_MAYU ? pv->mayu_w[a]
                                             : pv->eye_w[a];
        bool same = last_morph_valid[a][sl];
        if (same) {
          for (unsigned k = 0; k < ms->targets; k++)
            if (fabsf(ws[k] - last_morph_w[a][sl][k]) > 1e-3f) {
              same = false;
              break;
            }
        }
        if (!same) {
          morph_apply(scene, vbo, a, sl, ws);
          GSPGPU_FlushDataCache(vbo + ms->first, ms->count * sizeof(Vertex));
          memcpy(last_morph_w[a][sl], ws, ms->targets * sizeof(float));
          last_morph_valid[a][sl] = true;
        }
      }
  if (dirty) {
    u32 *out = hud.data;
    unsigned start = dirty==HUD_CONTROLS ? 224 : 0;
    hud_pack_from(start,out,overlay,ui_alpha_mode ? ui_alpha : NULL,
                  pv ? hit_alpha : NULL);
    GSPGPU_FlushDataCache(out+512*start,512*(240-start)*sizeof *out);
  }
  bool arriving=entry_ms>=ENTRY_DIM_MS && current_pv==-1 && !pv && entry_ready;
  if (arriving) build_entry((entry_ms-ENTRY_DIM_MS)*.001f);
  u32 sky = chance ? 0xf8d888ffu : 0x78c0efffu;
  if (!pv)
    sky = is_title            ? 0xffffffffu
          : current_pv == -11 ? 0x000000ffu
          : current_pv == -10 ? 0x101830ffu
          : pose_kind >= 2    ? 0x040710ffu
                              : 0x020714ffu;
  for (int eye = 0; eye < (stereo > 0.f ? 2 : 1); eye++) {
    C3D_RenderTarget *target = eye ? right_eye : screen;
    C3D_RenderTargetClear(target, C3D_CLEAR_ALL, sky, 0);
    C3D_FrameDrawOn(target);
    C3D_Mtx proj, view, m;
    float ex = 2.0f * sinf(time * 0.55f), ey = 4.0f, ez = 12.0f;
    float tx = 0.0f, ty = 3.6f, tz = 0.0f;
    switch (cam) {
    case 1:
      ex = 1.1f * sinf(time * 0.5f);
      ey = 5.4f;
      ez = 6.8f;
      ty = 5.2f;
      break;
    case 2:
      ex = -5.5f + sinf(time * 0.4f);
      ey = 4.3f;
      ez = 10.2f;
      ty = 3.8f;
      break;
    case 3:
      ex = 5.5f + sinf(time * 0.4f);
      ey = 4.3f;
      ez = 10.2f;
      ty = 3.8f;
      break;
    case 4:
      ex = 1.8f * cosf(time * 0.45f);
      ey = 2.1f;
      ez = 9.5f;
      ty = 4.2f;
      break;
    case 5:
      ex = 3.5f * sinf(time * 0.35f);
      ey = 6.8f;
      ez = 11.5f;
      ty = 3.2f;
      break;
    default:
      break;
    }
    if (!pv) {
      if (is_title) {
        /* Authentic camera_01 from TIT_00_00_00..04.igb */
        if (current_pv == -2) {
          ex = tx = 9.2082f;
          ey = ty = 6.0f;
          ez = 301.3408f;
        } else if (current_pv == -4) {
          ex = tx = 0.0f;
          ey = ty = 5.5289f;
          ez = 172.3607f;
        } else {
          ex = tx = 9.0f;
          ey = ty = 6.0f;
          ez = 277.6685f;
        }
      } else if (in_room) {
        float angle=home_yaw_deg*.017453293f;
        float zoom=home_zoom;
        if (room_auto) {
          angle=.68f*sinf(time*.26f);
          zoom=.46f+.38f*cosf(time*.33f);
        }
        float radius=8.4f-3.5f*zoom;
        tx=room_focus_x;
        tz=room_focus_z;
        ty=3.65f+1.15f*zoom;
        ex=fmaxf(-12.0f,tx+radius*sinf(angle));
        ez=fminf(10.8f,tz+radius*cosf(angle));

        ey=ty+1.5f+room_pitch;
        if (ez>7.5f && ex>-4.2f) ey=fmaxf(ey,5.4f);
      } else if (current_pv == -11) {
        /* Keep the PSP crane timing. Frame the spotlight on field_sys layer 3.
         */
        float u = time < 1.0f ? 0.0f : time > 2.0f ? 1.0f : (time - 1.0f);
        ex = 0.0f;
        ey = 23.473f;
        ez = 41.2986f;
        tx = 0.0f;
        ty = 5.973f - 4.0f * u;
        tz = 0.0f;
      } else if (current_pv == -1) {
        /* Authentic PSP HOM_00_00_00C.igb camera_base_00 / zoomin / zoomout */
        float z = home_zoom;
        if (z >= 0.0f) {
          ex = 0.0f;
          ey = 4.6939f + (5.6188f - 4.6939f) * z;
          ez = 41.2888f + (25.7000f - 41.2888f) * z;
          tx = 0.0f;
          ty = 4.6939f + (5.4708f - 4.6939f) * z;
          tz = 0.0f;
        } else {
          float w = -z;
          ex = 0.0f;
          ey = 4.6939f + (3.9730f - 4.6939f) * w;
          ez = 41.2888f + (56.2986f - 41.2888f) * w;
          tx = 0.0f;
          ty = 4.6939f + (3.9730f - 4.6939f) * w;
          tz = 0.0f;
        }
      } else if (current_pv == -10 || pose_kind >= 2) {
        /* Authentic PSP HOM_00_00_00C.igb camera_base_01 for CLEAR */
        ex = 0.0f;
        ey = 3.97298f;
        ez = 56.29861f;
        tx = 0.0f;
        ty = 3.97298f;
        tz = 0.0f;
      } else {
        ex = 0.40f * sinf(time * 0.4f);
        ey = 4.6f + 0.10f * sinf(time * 0.6f);
        ez = 8.6f + 0.20f * cosf(time * 0.3f);
        ty = 4.3f;
      }
    }
    Shot shot;
    bool shot_valid =
        current_pv == -7 ? motion_camera(clip, 1, time, &shot) :
        pv && motion_camera(clip, pv->camera,
                            time - pv->camera_start_us * .000001f, &shot);
    if (shot_valid) {
      Mtx_PerspTilt(&proj, shot.fovy, 400.f / 240, .1f, 700.f, false);
      Mtx_LookAt(&view, FVec3_New(shot.eye[0], shot.eye[1], shot.eye[2]),
                 FVec3_New(shot.target[0], shot.target[1], shot.target[2]),
                 FVec3_New(shot.up[0], shot.up[1], shot.up[2]), false);
    } else {
      bool is_home = (!pv && current_pv == -1);
      float fov =
          is_title
              ? (((current_pv == -2 || current_pv == -4 || current_pv == -6)
                      ? 3.0932f
                      : 3.6661f) *
                 0.017453293f)
          : in_room ? .94f
          : (is_res || is_home) ? 0.16085f
                                : 0.70f;
      float near_z = is_title ? 60.0f : (is_res || is_home) ? 10.0f : 0.1f;
      float far_z = is_title ? 1000.0f : (is_res || is_home) ? 1500.0f : 700.0f;
      Mtx_PerspTilt(&proj, fov, 400.f / 240, near_z, far_z, false);
      Mtx_LookAt(&view, FVec3_New(ex, ey, ez), FVec3_New(tx, ty, tz),
                 FVec3_New(0, 1, 0), false);
    }
    // Translate along the camera-local X axis. Compensate in projection
    // at the look-at distance. The orthographic HUD stays at screen depth.
    if (stereo > 0.f) {
      float focus = fmaxf(.1f, -view.r[2].w);
      if (pv) {
        float dx = shot_valid ? shot.eye[0] - shot.target[0] : ex - tx;
        float dy = shot_valid ? shot.eye[1] - shot.target[1] : ey - ty;
        float dz = shot_valid ? shot.eye[2] - shot.target[2] : ez - tz;
        focus = fmaxf(.1f, sqrtf(dx * dx + dy * dy + dz * dz));
      }
      float shift = (eye ? -1.f : 1.f) * stereo * .014f * focus /
                    fmaxf(.1f, fabsf(proj.r[1].x));
      view.r[0].w += shift;
      proj.r[1].z += proj.r[1].x * shift / focus;
    }
    Mtx_Multiply(&m, &proj, &view);
    C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
    /* Pass 1: static stage meshes (including authentic field_sys.igb in RESULT)
     */
    use_static_pipeline();
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, loc, &m);
    for (int pass = 0; pass < 3; pass++) {
      if (pass == 0) {
        C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
        C3D_AlphaTest(true, GPU_GREATER, 16);
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
                       GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA,
                       GPU_ONE_MINUS_SRC_ALPHA);
      } else if (pass == 1) {
        C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_COLOR);
        C3D_AlphaTest(true, GPU_GREATER, 4);
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
                       GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA,
                       GPU_ONE_MINUS_SRC_ALPHA);
      } else {
        C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_COLOR);
        C3D_AlphaTest(false, GPU_ALWAYS, 0);
      }
      unsigned last_sblend = 0;
      for (unsigned i = 0; i < scene->stage_meshes; i++) {
        Mesh *mesh = scene->mesh + i;
        int mp = mesh->blend == 0 ? 0 : mesh->blend == 1 ? 1 : 2;
        if (!draw_count[i] || mp != pass)
          continue;
        if (pass == 2 && mesh->blend != last_sblend) {
          last_sblend = mesh->blend;
          GPU_BLENDEQUATION beq =
              mesh->blend == 4 ? GPU_BLEND_REVERSE_SUBTRACT : GPU_BLEND_ADD;
          C3D_AlphaBlend(beq, GPU_BLEND_ADD,
                         mesh->blend == 3 ? GPU_ONE : GPU_SRC_ALPHA, GPU_ONE,
                         GPU_ONE, GPU_ZERO);
        }
        if (pv && mesh->field_id && mesh->field_id != pv->field)
          continue;
        if (current_pv == -10 && mesh->field_id != 1)
          continue;
        if (current_pv == -11 && mesh->field_id != 3)
          continue;
        // Opaque stand-ins for animated FX planes occlude the menu camera.
        if (current_pv == -1 && (mesh->texture == 5 || mesh->texture == 6))
          continue;
        C3D_TexBind(0, textures + mesh->texture);
        C3D_DrawElements(GPU_TRIANGLES, draw_count[i], C3D_UNSIGNED_SHORT,
                         indices + mesh->offset);
      }
    }
    C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
    C3D_AlphaTest(true, GPU_GREATER, 16);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
                   GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA,
                   GPU_ONE_MINUS_SRC_ALPHA);
    /* Pass 2: GPU-skinned body meshes */
    bool title_sil = is_title || arriving;
    if (title_sil) {
      C3D_TexEnv *env = C3D_GetTexEnv(0);
      C3D_TexEnvInit(env);
      C3D_TexEnvSrc(env, C3D_RGB, GPU_CONSTANT, 0, 0);
      C3D_TexEnvFunc(env, C3D_RGB, GPU_REPLACE);
      C3D_TexEnvSrc(env, C3D_Alpha, GPU_TEXTURE0, 0, 0);
      C3D_TexEnvFunc(env, C3D_Alpha, GPU_REPLACE);
      C3D_TexEnvColor(env, arriving ? 0xffffffb0u : 0xffddef81u);
    }
    use_skin_pipeline();
    C3D_Mtx m_char = m;
    if (is_res) {
      static const float res_pos[6][3] = {
          {0.0f, 0.2f, -0.5f},   {0.0f, -2.0f, 37.5f},  {-0.0f, -2.0f, 35.0f},
          {-0.3f, -1.8f, 35.0f}, {-0.5f, -1.6f, 34.0f}, {0.0f, -1.8f, 39.1f}};
      unsigned r = result_rank <= 5u ? result_rank : 0u;
      C3D_Mtx tr;
      Mtx_Identity(&tr);
      if (current_pv == -11)
        Mtx_RotateY(&tr, -0.78539816f, true);
      tr.r[0].w = res_pos[r][0];
      tr.r[1].w = res_pos[r][1];
      tr.r[2].w = res_pos[r][2];
      if (current_pv == -11) {
        /* Align the falling actor with the fixed spotlight. The root moves
         * toward screen left as the knees hit the floor. */
        float u = fminf(1.f, fmaxf(0.f, (time - 1.f) / .8f));
        tr.r[0].w += 1.65f + .80f * u * u * (3.f - 2.f*u);
        tr.r[1].w += .35f;
      }
      Mtx_Multiply(&m_char, &m, &tr);
    } else if (!pv && current_pv == -1 && fabsf(home_yaw_deg) > 0.01f) {
      C3D_Mtx ry;
      Mtx_Identity(&ry);
      Mtx_RotateY(&ry, home_yaw_deg * 0.017453293f, true);
      Mtx_Multiply(&m_char, &m, &ry);
    }
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, skin_mvp_loc, &m_char);
    for (int actor = 0; actor < 2; actor++) {
      if ((actor && !scene->second.end))
        break;
      if (!actor) {
        if ((pv && pv->hidden) || (!pv && char_hidden))
          continue;
      } else if (!partner_ready) {
        continue;
      }
      if (title_sil && current_pv == -3)
        C3D_TexEnvColor(C3D_GetTexEnv(0), actor ? 0xff5454ffu : 0xffff5536u);
      else if (title_sil && current_pv == -4)
        C3D_TexEnvColor(C3D_GetTexEnv(0), actor ? 0xff5be4ffu : 0xff65f6ffu);
      else if (title_sil && current_pv == -5)
        C3D_TexEnvColor(C3D_GetTexEnv(0), 0xffe8ff58u);
      else if (title_sil && current_pv == -6)
        C3D_TexEnvColor(C3D_GetTexEnv(0), 0xffdcafefu);
      Rig *r = &scene->second;
      bool sub = actor && r->end;
      unsigned first = sub ? r->first : scene->stage_meshes,
               split = sub ? r->split : scene->body_meshes,
               end = sub ? r->end : (r->end ? r->first : scene->nm);
      unsigned body = sub ? r->body_bones : scene->body_bones;
      unsigned last_blend = 0;
      int uploaded = -1;
      for (int cp = 0; cp < 2; cp++) {
        if (cp == 0) {
          C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
          C3D_AlphaTest(true, GPU_GREATER, 16);
        } else {
          C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_COLOR);
          C3D_AlphaTest(true, GPU_GREATER, 4);
        }
        for (unsigned i = first; i < end; i++) {
          Mesh *mesh = scene->mesh + i;
          int mp = mesh->blend == 0 ? 0 : 1;
          if (!draw_count[i] || mp != cp)
            continue;
          if (mesh->blend != last_blend) {
            last_blend = mesh->blend;
            if (last_blend >= 2)
              C3D_AlphaBlend(
                  last_blend == 4 ? GPU_BLEND_REVERSE_SUBTRACT : GPU_BLEND_ADD,
                  GPU_BLEND_ADD, last_blend == 3 ? GPU_ONE : GPU_SRC_ALPHA,
                  GPU_ONE, GPU_ONE, GPU_ZERO);
            else
              C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
                             GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA,
                             GPU_ONE_MINUS_SRC_ALPHA);
          }
          int region = i >= split ? 1 : 0;
          if (region != uploaded) {
            const uint8_t *bm_map =
                sub ? r->bone_map[region] : scene->bone_map[region];
            unsigned bm_cnt =
                sub ? r->bone_map_n[region] : scene->bone_map_n[region];
            upload_bones_mapped(region == 0 ? 0 : body, bm_map, bm_cnt,
                                actor ? partner : bm);
            uploaded = region;
          }
          C3D_TexBind(0, textures + mesh->texture);
          C3D_DrawElements(GPU_TRIANGLES, draw_count[i], C3D_UNSIGNED_SHORT,
                           indices + mesh->offset);
        }
      }
      if (last_blend >= 2)
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
                       GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA,
                       GPU_ONE_MINUS_SRC_ALPHA);
    }
    C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
    C3D_AlphaTest(true, GPU_GREATER, 16);
    /* Pass 4: 2D HUD overlay */
    if (title_sil) {
      C3D_TexEnv *env = C3D_GetTexEnv(0);
      C3D_TexEnvInit(env);
      C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
      C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
    }
    use_static_pipeline();
    Mtx_OrthoTilt(&m, 0, 400, 240, 0, -1, 1, false);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, loc, &m);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    if (arriving) draw_entry();
    if (!pv && overlay_mode == 1) {
      /* Dim background behind CONFIRM popup */
      C3D_TexEnv *env = C3D_GetTexEnv(0);
      C3D_TexEnvInit(env);
      C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, 0, 0);
      C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
      C3D_AlphaTest(false, GPU_ALWAYS, 0);
      C3D_DrawArrays(GPU_TRIANGLE_STRIP, scene->nv + 8, 4);
      env = C3D_GetTexEnv(0);
      C3D_TexEnvInit(env);
      C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
      C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
      C3D_AlphaTest(true, GPU_GREATER, 16);
    } else if (!pv && overlay_mode == 2 && result_ok) {
      /* True 8-bit alpha-blended result_win_nm.png over 3D Miku in spotlight */
      C3D_AlphaTest(false, GPU_ALWAYS, 0);
      C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
                     GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA,
                     GPU_ONE_MINUS_SRC_ALPHA);
      C3D_TexBind(0, &result_panel);
      C3D_DrawArrays(GPU_TRIANGLE_STRIP, scene->nv + 4, 4);
      C3D_AlphaTest(true, GPU_GREATER, 16);
    }
    C3D_TexBind(0, &hud);
    C3D_DrawArrays(GPU_TRIANGLE_STRIP, scene->nv, 4);
    if (fade_alpha > 0) {
      int fa = fade_alpha > 255 ? 255 : fade_alpha;
      C3D_TexEnv *env = C3D_GetTexEnv(0);
      C3D_TexEnvInit(env);
      C3D_TexEnvSrc(env, C3D_Both, GPU_CONSTANT, 0, 0);
      C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
      C3D_TexEnvColor(env, ((u32)fa << 24) |
                               (fade_is_white ? 0x00ffffffu : 0x00000000u));
      C3D_AlphaTest(false, GPU_ALWAYS, 0);
      C3D_DrawArrays(GPU_TRIANGLE_STRIP, scene->nv + 12, 4);
      env = C3D_GetTexEnv(0);
      C3D_TexEnvInit(env);
      C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
      C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
      C3D_AlphaTest(true, GPU_GREATER, 16);
    }
  }
  C3D_FrameEnd(0);
  return true;
}
void renderer_draw_2d(uint16_t *overlay, bool dirty) {
  if (!initialized || !screen || !scene || !vbo)
    return;
  if (!C3D_FrameBegin(C3D_FRAME_SYNCDRAW))
    return;
  bool stereo = stereo_level() > 0.f;
  set_stereo(stereo);
  if (dirty) {
    hud_pack(hud.data, overlay, NULL, NULL);
    GSPGPU_FlushDataCache(hud.data, 512 * 240 * 4);
  }
  // A flat image belongs at zero parallax. Keep stereo output live across loads.
  C3D_TexEnv *env = C3D_GetTexEnv(0);
  for (int eye = 0; eye < (stereo ? 2 : 1); ++eye) {
    C3D_RenderTarget *target = eye ? right_eye : screen;
    C3D_RenderTargetClear(target, C3D_CLEAR_ALL, 0x000000ffu, 0);
    C3D_FrameDrawOn(target);
    use_static_pipeline();
    C3D_Mtx m;
    Mtx_OrthoTilt(&m, 0, 400, 240, 0, -1, 1, false);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, loc, &m);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_AlphaTest(false, GPU_ALWAYS, 0);

    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, 0, 0);
    C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
    C3D_TexBind(0, &hud);
    C3D_DrawArrays(GPU_TRIANGLE_STRIP, scene->nv, 4);
  }
  env = C3D_GetTexEnv(0);
  C3D_TexEnvInit(env);
  C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
  C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
  C3D_AlphaTest(true, GPU_GREATER, 16);
  C3D_FrameEnd(0);
}
void renderer_close(void) {
  // Deleting linked targets drains the command queue. Do not wait for
  // another pair of LCD refresh events after APT has requested shutdown.
  if (right_eye) {
    C3D_RenderTargetDelete(right_eye);
    right_eye = NULL;
  }
  if (screen) {
    C3D_RenderTargetDelete(screen);
    screen = NULL;
  }
  set_stereo(false);

  graphics=VIDEO_STEREO;
  release_scene_gpu();
  if (scene) {
    free(scene);
    scene = NULL;
  }
  if (result_ok && result_panel.data) {
    C3D_TexDelete(&result_panel);
    result_panel.data = NULL;
    result_ok = false;
  }
  for (unsigned i=0;i<5;i++) if (entry_tex[i].data) { C3D_TexDelete(&entry_tex[i]); entry_tex[i].data=NULL; }
  entry_ready=false;
  if (hud.data) {
    C3D_TexDelete(&hud);
    hud.data = NULL;
  }
  if (skin_linked) {
    shaderProgramFree(&skin_program);
    skin_linked = false;
  }
  if (skin_binary) {
    DVLB_Free(skin_binary);
    skin_binary = NULL;
  }
  if (linked) {
    shaderProgramFree(&program);
    linked = false;
  }
  if (binary) {
    DVLB_Free(binary);
    binary = NULL;
  }
  if (initialized) {
    C3D_Fini();
    initialized = false;
  }
}
