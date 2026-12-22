#ifndef ICELINK_SCREEN_H
#define ICELINK_SCREEN_H

#include "scene.h"
#include "text.h"

struct screen {
	char **rows;
	int w, h;
	int ids[SCENE_LAYERS];
	char *layer[SCENE_LAYERS];
	int nl;
	int img_id[SCENE_IMAGES], img_serial[SCENE_IMAGES];
	int nimg;
};

int screen_encode(struct screen *s, const struct scene *sc, struct buf *out);
void screen_forget(struct screen *s);
void screen_layer(const struct scene *sc, const struct layer *l, struct buf *b);

#endif
