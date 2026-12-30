#pragma once
#include "dsc.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
bool renderer_open(const char *root, FILE *log);
bool renderer_set_pv(const char *root, int pv, const char *mod, FILE *log);
const char *renderer_module(void);
void renderer_close(void);
void renderer_room_camera(float pitch, bool automatic, bool locked);
void renderer_set_pose(int pose_kind);
void renderer_set_overlay_mode(int overlay_mode);
void renderer_set_fade(int alpha255, bool white);
void renderer_set_result_rank(unsigned rank);
void renderer_set_home_cam(float yaw_deg, float zoom);
void renderer_set_entry(unsigned ms);
void renderer_set_hide_char(bool hide);
enum { HUD_CLEAN, HUD_FULL, HUD_CONTROLS };
bool renderer_draw(float time, const PvState *pv, uint16_t *overlay,
                   int dirty);
void renderer_draw_2d(uint16_t *overlay, bool dirty);
bool renderer_video(unsigned preset);
