#ifndef ICELINK_WALLSCENE_H
#define ICELINK_WALLSCENE_H

#include "scene.h"


#define WALLSCENE_TWO 100
#define WALLSCENE_FORM 23
#define WALLSCENE_HEAD 6

enum {
	LAYER_WALL_IN = 14,
	LAYER_WALL_OUT,
	LAYER_WALL_RULE,
	LAYER_WALL_PANEL,
	LAYER_WALL_SIDE,
	LAYER_WALL_HELP,
	LAYER_WALL_EDIT,
	LAYER_WALL_BUTTONS,
	LAYER_WALL_ACTS,
	LAYER_WALL_INROWS,
	LAYER_WALL_OUTROWS,
	LAYER_WALL_WARN
};

void wallscene_rule(const struct m_rule *x, char *out, size_t size);
void wallscene_build(struct scene *sc, const struct app *a);

#endif
