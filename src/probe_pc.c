#include "probe.h"
#include <SDL.h>
#include <string.h>

/* One rectangle per entry, grouped by ID. Brightness encodes log2(size). */
static void draw(SDL_Renderer *renderer, SDL_Window *window, Cpk *c,
                 unsigned archive, unsigned id) {
  const CpkEntry *e = cpk_id(c, id);
  char title[512];
  snprintf(title, sizeof title,
           "diva3ds M0 | %s | ID %u | %s | %u bytes | Tab: archive, arrows: ID",
           archives[archive], id, e->name, e->size);
  SDL_SetWindowTitle(window, title);
  SDL_SetRenderDrawColor(renderer, 12, 21, 30, 255);
  SDL_RenderClear(renderer);
  for (uint32_t i = 0; i < c->count; i++) {
    unsigned level = 0;
    for (uint32_t n = c->items[i].size; n; n >>= 1)
      level++;
    SDL_Rect cell = {16 + (int)(i % 80) * 10, 16 + (int)(i / 80) * 10, 8, 8};
    if (i == id)
      SDL_SetRenderDrawColor(renderer, 255, 180, 66, 255);
    else
      SDL_SetRenderDrawColor(renderer, 18, 42 + 6 * level, 60 + 5 * level, 255);
    SDL_RenderFillRect(renderer, &cell);
  }
  SDL_RenderPresent(renderer);
}
int main(int argc, char **argv) {
  if (argc < 2 || argc > 3)
    return 2;
  const char *root = argv[1];
  bool headless = argc == 3 && !strcmp(argv[2], "--headless");
  if (!probe(root, stdout))
    return 1;
  if (SDL_Init(SDL_INIT_VIDEO)) {
    fprintf(stderr, "%s\n", SDL_GetError());
    return 1;
  }
  SDL_Window *w = SDL_CreateWindow("diva3ds M0", SDL_WINDOWPOS_CENTERED,
                                   SDL_WINDOWPOS_CENTERED, 832, 412,
                                   headless ? SDL_WINDOW_HIDDEN : 0);
  SDL_Renderer *r = w ? SDL_CreateRenderer(w, -1, SDL_RENDERER_SOFTWARE) : NULL;
  if (!r) {
    fprintf(stderr, "%s\n", SDL_GetError());
    SDL_Quit();
    return 1;
  }
  unsigned a = 0, id = 0;
  int result = 0;
  Cpk c = {0};
  for (;;) {
    if (!c.file && !open_archive(&c, root, a)) {
      result = 1;
      break;
    }
    draw(r, w, &c, a, id);
    if (headless) {
      cpk_close(&c);
      if (++a == ARCHIVE_COUNT)
        break;
      continue;
    }
    SDL_Event event;
    if (!SDL_WaitEvent(&event)) {
      result = 1;
      break;
    }
    if (event.type == SDL_QUIT)
      break;
    if (event.type != SDL_KEYDOWN)
      continue;
    SDL_Keycode key = event.key.keysym.sym;
    if (key == SDLK_ESCAPE)
      break;
    if (key == SDLK_TAB) {
      cpk_close(&c);
      a = (a + 1) % ARCHIVE_COUNT;
      id = 0;
    } else if (key == SDLK_RIGHT)
      id = (id + 1) % c.count;
    else if (key == SDLK_LEFT)
      id = (id + c.count - 1) % c.count;
    else if (key == SDLK_DOWN && id + 80 < c.count)
      id += 80;
    else if (key == SDLK_UP && id >= 80)
      id -= 80;
  }
  cpk_close(&c);
  SDL_DestroyRenderer(r);
  SDL_DestroyWindow(w);
  SDL_Quit();
  return result;
}
