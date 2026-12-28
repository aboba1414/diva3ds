#include "probe.h"
#include <string.h>
const char *const archives[ARCHIVE_COUNT] = {"starting", "script", "sound",
                                             "data", "umddata"};
bool open_archive(Cpk *c, const char *root, unsigned i) {
  char path[1024];
  if (i >= ARCHIVE_COUNT)
    return false;
  int n = snprintf(path, sizeof path, "%s/diva2ex%s.cpk", root, archives[i]);
  return n > 0 && (size_t)n < sizeof path && cpk_open(c, path);
}
bool probe(const char *root, FILE *log) {
  static const uint32_t counts[] = {2, 301, 156, 2952, 200};
  bool ok = true;
  for (unsigned i = 0; i < ARCHIVE_COUNT; i++) {
    Cpk c;
    if (!open_archive(&c, root, i)) {
      fprintf(log, "%-10s OPEN FAILED\n", archives[i]);
      ok = false;
      continue;
    }
    const char *names[] = {"wng_01.png", "pv_37_easy.dsc", "BGM_PV_37.aix",
                           "se_sy_07.adx", "ef_candle_edit.igb"};
    const char *magic[] = {"\x89PNG", "\1\0\0\0", "AIXF", "\x80\0\0\x24",
                           "\10\5\0\0"};
    const CpkEntry *e = cpk_find(&c, names[i]);
    uint8_t buf[4];
    bool valid = c.count == counts[i] && e && cpk_read(&c, e, 0, buf, 4) &&
                 !memcmp(buf, magic[i], 4);
    if (valid && i == 2)
      valid = cpk_read(&c, e, 6144, buf, 4) && !memcmp(buf, "AIXP", 4) &&
              cpk_read(&c, e, 6160, buf, 4) && !memcmp(buf, "\x80\0\0\x24", 4);
    fprintf(log, "%-10s %4lu files  %s\n", archives[i], (unsigned long)c.count,
            valid ? "OK" : "FAIL");
    ok = ok && valid;
    cpk_close(&c);
  }
  fprintf(log, "M0 %s\n", ok ? "PASS" : "FAIL");
  return ok;
}
