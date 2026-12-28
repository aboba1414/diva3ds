#include "video/movie.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
  static uint16_t frame[400 * 240];
  int16_t pcm[1470 * 2];
  assert(argc == 2);
  Movie *m = movie_open(argv[1]);
  assert(m);
  unsigned frames = 0, signal = 0;
  while (movie_frame(m, frame)) {
    movie_audio(m, pcm, 1024);
    movie_audio(m, (char *)pcm + 1024, sizeof pcm - 1024);
    for (unsigned i = 0; i < 2940; i++)
      signal += pcm[i] != 0;
    frames++;
  }
  movie_close(m);
  printf("%u movie frames, %u nonzero samples\n", frames, signal);
  assert(frames == 3186 && signal);
}
