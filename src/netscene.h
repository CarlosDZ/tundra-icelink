#ifndef ICELINK_NETSCENE_H
#define ICELINK_NETSCENE_H

#include "scene.h"

#define NETSCENE_TOP 3
#define NETSCENE_DX 3
#define NETSCENE_STRIP 3
#define CARD_LINES 12
#define CARD_TEXT 96

enum { LAYER_TREE = 9, LAYER_CARDS, LAYER_CARD, LAYER_FIELD };

#define CARD_ACTS 6

struct card {
	char line[CARD_LINES][CARD_TEXT];
	int n, nact;
	unsigned warn;
	struct button act[CARD_ACTS];
};

int netscene_channel(int freq);
void netscene_span(long s, char *out, size_t size);
void netscene_card(const struct app *a, const struct netmap *map, int i,
                   int64_t now, struct card *c);
void netscene_build(struct scene *sc, const struct app *a, int64_t now);

#endif
