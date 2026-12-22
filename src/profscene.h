#ifndef ICELINK_PROFSCENE_H
#define ICELINK_PROFSCENE_H

#include "scene.h"

#define PROFSCENE_TOP 3

enum { LAYER_PROF_CUR = 20, LAYER_PROF_BOX };

void profscene_value(const struct app *a, const char *key, const char *value,
                     char *out, size_t size);
void profscene_build(struct scene *sc, const struct app *a);

#endif
