#ifndef ICELINK_TORSCENE_H
#define ICELINK_TORSCENE_H

#include "scene.h"

#define TORSCENE_TOP 5
#define TORSCENE_SIDE 18
#define TORSCENE_RELAY 36
#define TORSCENE_TWO 100
#define TORSCENE_THREE 140
#define TORSCENE_CAPTCHA 2
#define TORSCENE_MAP 3
#define TORSCENE_FOCUS 4
#define TORSCENE_CIRC 10
#define TORSCENE_DIM 70
#define TORSCENE_OWN 16

enum {
	LAYER_TOR_PBRIDGE = 20,
	LAYER_TOR_PMAP,
	LAYER_TOR_PRELAY,
	LAYER_TOR_PCIRC,
	LAYER_TOR_ACTS,
	LAYER_TOR_RELAYBT,
	LAYER_TOR_MAP = 26,
	LAYER_TOR_SEL,
	LAYER_TOR_CUR = 30,
	LAYER_TOR_CARD,
	LAYER_TOR_BOX,
	LAYER_TOR_CHIPS,
	LAYER_TOR_ONE = 40,
	LAYER_TOR_REST = LAYER_TOR_ONE + TORSCENE_OWN
};

struct torscene_map {
	int on, x, y, w, h;
	const struct tormap *m;
};

struct torscene_map torscene_layout(const struct scene *sc,
                                    const struct app *a);

void torscene_status(const struct m_tor *t, char *out, size_t size);
void torscene_build(struct scene *sc, const struct app *a);

#endif
