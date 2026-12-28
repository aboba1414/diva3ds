#ifndef DIVA_PROBE_H
#define DIVA_PROBE_H
#include "cpk.h"
#define ARCHIVE_COUNT 5
extern const char *const archives[ARCHIVE_COUNT];
bool open_archive(Cpk *c, const char *root, unsigned i);
bool probe(const char *root, FILE *log);
#endif
