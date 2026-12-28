#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct Movie Movie;
Movie *movie_open(const char *path);
void movie_close(Movie *m);
bool movie_frame(Movie *m, uint16_t *dst);
#ifndef __3DS__
void movie_audio(Movie *m, void *dst, unsigned bytes);
#endif
