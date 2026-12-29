#ifndef ICELINK_ICEWALL_H
#define ICELINK_ICEWALL_H

#include "app.h"

#define WALL_ANY "any"

enum { WALL_IN, WALL_OUT };

enum {
	WK_VERDICT,
	WK_INTERFACE,
	WK_PROTOCOL,
	WK_PORT,
	WK_FROM,
	WK_TO,
	WK_PROFILE
};

extern const char *const icewall_keys[WALL_KEYS];

int icewall_col(const struct m_rule *x);
int icewall_rows(const struct app *a, int col, int *rows, int max);
int icewall_cursor(const struct app *a, int col, const int *rows, int n);
int icewall_tor(const struct model *m);
int icewall_typed(int key);
int icewall_options(const struct app *a, int key, char (*opts)[MODEL_VALUE],
                    int max);
int icewall_choice(const struct rdraft *d, int key,
                   char (*opts)[MODEL_VALUE], int n);
int icewall_port_ok(const struct rdraft *d);
int icewall_dirty(const struct rdraft *d);
void icewall_open(struct app *a, struct acts *out);
void icewall_key(struct app *a, const struct key *k, struct acts *out);
void icewall_click(struct app *a, enum zone_kind kind, int ref,
                   struct acts *out);
void icewall_changed(struct app *a, int changed, struct acts *out);
void icewall_sudo_done(struct app *a, int status, const char *text,
                       struct acts *out);

#endif
