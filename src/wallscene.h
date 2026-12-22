#ifndef ICELINK_WALLSCENE_H
#define ICELINK_WALLSCENE_H

#include "scene.h"

#define WALLSCENE_TOP 3

void wallscene_rule(const struct m_rule *x, char *out, size_t size);
void wallscene_build(struct scene *sc, const struct app *a);

#endif
