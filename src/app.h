#ifndef ICELINK_APP_H
#define ICELINK_APP_H

#include <stdint.h>

#include "keys.h"
#include "model.h"

#define APP_ACTS 8

enum section { SEC_MENU, SEC_NETWORK, SEC_PROFILES, SEC_TOR, SEC_ICEWALL };

enum { BUTTONS = 4 };

enum act_kind { ACT_SEND = 1, ACT_QUIT };

struct act {
	int kind;
	enum req req;
	char line[PROTO_LINE];
};

struct acts {
	struct act a[APP_ACTS];
	int n;
};

enum zone_kind { ZONE_NONE, ZONE_BUTTON };

struct app {
	int w, h;
	enum section sec;
	int sel;
	struct model m;
};

void app_init(struct app *a, int w, int h);
void app_resize(struct app *a, int w, int h);
void app_online(struct app *a, struct acts *out);
void app_offline(struct app *a);
void app_key(struct app *a, const struct key *k, int64_t now, struct acts *out);
void app_click(struct app *a, enum zone_kind kind, int ref, int64_t now,
               struct acts *out);
void app_line(struct app *a, const char *line, int64_t now, struct acts *out);

#endif
