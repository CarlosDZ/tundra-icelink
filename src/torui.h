#ifndef ICELINK_TORUI_H
#define ICELINK_TORUI_H

#include "app.h"

#define TORUI_KINDS 2
#define TORUI_BRIDGES 5

extern const char *const torui_kinds[TORUI_KINDS];
extern const char *const torui_bridges[TORUI_BRIDGES];

void torui_open(struct app *a, struct acts *out);
void torui_key(struct app *a, const struct key *k, struct acts *out);
void torui_click(struct app *a, enum zone_kind kind, int ref,
                 struct acts *out);
int torui_bridge(const struct app *a);
void torui_changed(struct app *a, int changed, struct acts *out);
int torui_cursor(const struct app *a);
const struct m_circ *torui_circ(const struct app *a, int i);
int torui_profiles(const struct app *a, char (*names)[TOR_NAME], int max);

#endif
