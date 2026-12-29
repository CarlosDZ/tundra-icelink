#ifndef ICELINK_APP_H
#define ICELINK_APP_H

#include <stdint.h>

#include "ipout.h"
#include "keys.h"
#include "model.h"
#include "netmap.h"
#include "profstate.h"
#include "tormap.h"
#include "torview.h"
#include "wallstate.h"

#define APP_ACTS 8
#define APP_MSG 160
#define FIELD_MAX 63
#define APP_POLL_MS 2000

enum section { SEC_MENU, SEC_NETWORK, SEC_PROFILES, SEC_TOR, SEC_ICEWALL };

enum { BUTTONS = 4 };

enum act_kind { ACT_SEND = 1, ACT_QUIT, ACT_IP, ACT_SUDO };

enum ip_query { IP_LINKS, IP_ADDRS, IP_ROUTES };

struct act {
	int kind, secret;
	enum req req;
	enum ip_query ip;
	char line[PROTO_LINE];
};

struct acts {
	struct act a[APP_ACTS];
	int n;
};

enum zone_kind {
	ZONE_NONE,
	ZONE_BUTTON,
	ZONE_NODE,
	ZONE_TAB,
	ZONE_KEY,
	ZONE_REVEAL,
	ZONE_OPTION,
	ZONE_TOGGLE
};

#define ZONE_KEY_REF(code, mods) ((int)((uint32_t)(code) | (uint32_t)(mods) << 24))

struct field {
	int on, show, len;
	char iface[MODEL_NAME], ssid[MODEL_SSID];
	char text[FIELD_MAX + 1];
};

struct netview {
	int tab, row, nmore, nscanning, nvirt, msg_err;
	char cur[NETMAP_KEY];
	char more[MODEL_IFACES][MODEL_NAME], scanning[MODEL_IFACES][MODEL_NAME];
	char connect_if[MODEL_NAME], msg[APP_MSG];
	int64_t nets_at, polled_at, status_at;
	struct field field;
	struct m_virt virt[VIRT_MAX];
};

struct app {
	int w, h;
	enum section sec;
	int sel;
	struct model m;
	struct netview net;
	struct profview prof;
	struct torview tor;
	struct wallview wall;
	char goto_profile[MODEL_NAME];
	int sudo_busy, sudo_for, askpass;
	const struct tormap *map;
	int nmap;
};

void app_init(struct app *a, int w, int h);
void app_resize(struct app *a, int w, int h);
void app_online(struct app *a, struct acts *out);
void app_offline(struct app *a);
void app_key(struct app *a, const struct key *k, int64_t now, struct acts *out);
void app_click(struct app *a, enum zone_kind kind, int ref, int64_t now,
               struct acts *out);
void app_line(struct app *a, const char *line, int64_t now, struct acts *out);
void app_ip(struct app *a, enum ip_query q, const char *text);
void app_sudo_done(struct app *a, int status, const char *text,
                   struct acts *out);
void app_tick(struct app *a, int64_t now, struct acts *out);
int app_next_ms(const struct app *a, int64_t now);
void app_send(struct acts *out, enum req r, const char *line);
void app_quit(struct acts *out);

#endif
