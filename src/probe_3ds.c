#include "probe.h"
#include <3ds.h>
#include <sys/stat.h>

int main(void) {
  const char *root = "sdmc:/miku3ds/data/psp_game/usrdir/media/afs";
  gfxInitDefault();
  consoleInit(GFX_TOP, NULL);
  printf("\x1b[36mDIVA3DS    /    M0    ARCHIVE CHECK\x1b[0m\n\n");
  mkdir("sdmc:/diva3ds", 0777);
  FILE *log = fopen("sdmc:/diva3ds/m0.log", "w+");
  bool ok = probe(root, log ? log : stdout);
  if (log) {
    rewind(log);
    char line[96];
    while (fgets(line, sizeof line, log))
      printf("%s", line);
    fclose(log);
  }
  if (!ok)
    printf("\nCheck the five archives in\n%s\n", root);
  printf("\nSTART   Exit\n");
  while (aptMainLoop()) {
    hidScanInput();
    if (hidKeysDown() & KEY_START)
      break;
    gfxFlushBuffers();
    gfxSwapBuffers();
    gspWaitForVBlank();
  }
  gfxExit();
  return ok ? 0 : 1;
}
