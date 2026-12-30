#include "app.h"

#include <stdio.h>
#include <string.h>

#include "icewall.h"
#include "network.h"
#include "profiles.h"
#include "text.h"
#include "torui.h"

void app_init(struct app *a, int w, int h) {
	memset(a, 0, sizeof(*a));
	model_init(&a->m);
	a->w = w;
	a->h = h;
}

void app_resize(struct app *a, int w, int h) {
	a->w = w;
	a->h = h;
}

static void act(struct acts *out, int kind, enum req r, const char *line) {
	if (out->n == APP_ACTS)
		return;
	struct act *x = &out->a[out->n++];
	x->kind = kind;
	x->req = r;
	snprintf(x->line, sizeof(x->line), "%s", line ? line : "");
}

void app_send(struct acts *out, enum req r, const char *line) {
	act(out, ACT_SEND, r, line);
}

void app_quit(struct acts *out) { act(out, ACT_QUIT, REQ_OTHER, NULL); }

static void send(struct acts *out, enum req r, const char *line) {
	app_send(out, r, line);
}

void app_online(struct app *a, struct acts *out) {
	a->m.online = 1;
	send(out, REQ_OTHER, "SUBSCRIBE");
	send(out, REQ_ALERTS, "ALERTS");
	send(out, REQ_STATUS, "STATUS");
	send(out, REQ_PROFILES, "PROFILES");
	send(out, REQ_TOR, "TOR");
	send(out, REQ_RULES, "RULES");
	send(out, REQ_VENDORS, "VENDORS");
}

void app_offline(struct app *a) { model_offline(&a->m); }

static void open_section(struct app *a, int button, int64_t now,
                         struct acts *out) {
	a->sel = button;
	a->sec = (enum section)(SEC_NETWORK + button);
	if (a->sec == SEC_NETWORK)
		network_open(a, now, out);
	else if (a->sec == SEC_PROFILES)
		profiles_open(a, now, out);
	else if (a->sec == SEC_TOR)
		torui_open(a, out);
	else if (a->sec == SEC_ICEWALL)
		icewall_open(a, out);
}

static void menu_key(struct app *a, const struct key *k, int64_t now,
                     struct acts *out) {
	uint32_t c = k->code;
	int col = a->sel % 2, row = a->sel / 2;
	if (k->mods & ~MOD_SHIFT)
		return;
	if (c >= '1' && c <= '4')
		open_section(a, (int)(c - '1'), now, out);
	else if (c == KEY_ENTER)
		open_section(a, a->sel, now, out);
	else if (c == 'h' || c == KEY_LEFT || c == 'l' || c == KEY_RIGHT)
		a->sel = row * 2 + (c == 'l' || c == KEY_RIGHT);
	else if (c == 'k' || c == KEY_UP || c == 'j' || c == KEY_DOWN)
		a->sel = (c == 'j' || c == KEY_DOWN) * 2 + col;
}

static int app_typing(const struct app *a) {
	switch (a->sec) {
	case SEC_NETWORK:
		return a->net.field.on;
	case SEC_PROFILES:
		return a->prof.field != PF_NONE ||
		       (a->prof.d.on && a->prof.d.mode == EM_TEXT);
	case SEC_TOR:
		return a->tor.searching || a->tor.step == TV_ANSWER;
	case SEC_ICEWALL:
		return a->wall.order || (a->wall.d.on && a->wall.d.mode == WM_TEXT);
	default:
		return 0;
	}
}

#define APP_UNSAVED "unsaved changes: q again quits, Ctrl+S saves them"

static int app_unsaved(struct app *a) {
	if (a->sec == SEC_PROFILES && a->prof.d.on && !a->prof.d.warned &&
	    profiles_dirty(&a->prof.d)) {
		a->prof.d.warned = 1;
		snprintf(a->prof.msg, sizeof(a->prof.msg), APP_UNSAVED);
		a->prof.msg_err = 1;
		return 1;
	}
	if (a->sec == SEC_ICEWALL && a->wall.d.on && !a->wall.d.warned &&
	    icewall_dirty(&a->wall.d)) {
		a->wall.d.warned = 1;
		snprintf(a->wall.msg, sizeof(a->wall.msg), APP_UNSAVED);
		a->wall.msg_err = 1;
		return 1;
	}
	return 0;
}

void app_key(struct app *a, const struct key *k, int64_t now,
             struct acts *out) {
	if (k->code == 'c' && k->mods == MOD_CTRL && k->type != KEY_RELEASE) {
		act(out, ACT_QUIT, REQ_OTHER, NULL);
		return;
	}
	if (k->code == 'q' && !k->mods && k->type != KEY_RELEASE &&
	    !app_typing(a)) {
		if (!app_unsaved(a))
			act(out, ACT_QUIT, REQ_OTHER, NULL);
		return;
	}
	if (a->sec == SEC_NETWORK) {
		network_key(a, k, now, out);
		return;
	}
	if (a->sec == SEC_PROFILES) {
		profiles_key(a, k, now, out);
		return;
	}
	if (a->sec == SEC_TOR) {
		torui_key(a, k, out);
		return;
	}
	if (a->sec == SEC_ICEWALL) {
		icewall_key(a, k, out);
		return;
	}
	if (k->type == KEY_RELEASE)
		return;
	if (a->sec == SEC_MENU) {
		menu_key(a, k, now, out);
		return;
	}
	if (k->code == KEY_ESC && !k->mods)
		a->sec = SEC_MENU;
}

void app_click(struct app *a, enum zone_kind kind, int ref, int64_t now,
               struct acts *out) {
	if (kind == ZONE_KEY) {
		char text[5] = "";
		struct key k = {.code = (uint32_t)ref & 0xffffff,
		                .mods = (unsigned)ref >> 24,
		                .type = KEY_PRESS};
		if (k.code >= 0x20 && k.code < KEY_ENTER && !k.mods) {
			k.len = utf8_encode(k.code, text);
			k.text = text;
		}
		app_key(a, &k, now, out);
		return;
	}
	if (a->sec == SEC_MENU && kind == ZONE_BUTTON && ref >= 0 && ref < BUTTONS)
		open_section(a, ref, now, out);
	else if (a->sec == SEC_NETWORK)
		network_click(a, kind, ref, now, out);
	else if (a->sec == SEC_PROFILES)
		profiles_click(a, kind, ref, now, out);
	else if (a->sec == SEC_TOR)
		torui_click(a, kind, ref, out);
	else if (a->sec == SEC_ICEWALL)
		icewall_click(a, kind, ref, out);
}

void app_line(struct app *a, const char *line, int64_t now, struct acts *out) {
	int changed = model_line(&a->m, line);
	if (changed & MODEL_STATUS_STALE)
		send(out, REQ_STATUS, "STATUS");
	if (changed & MODEL_TOR_STALE)
		send(out, REQ_TOR, "TOR");
	network_changed(a, changed, now, out);
	profiles_changed(a, changed, out);
	torui_changed(a, changed, out);
	icewall_changed(a, changed, out);
}

void app_sudo_done(struct app *a, int status, const char *text,
                   struct acts *out) {
	if (a->sudo_for == SEC_ICEWALL)
		icewall_sudo_done(a, status, text, out);
	else
		profiles_sudo_done(a, status, text, out);
}

void app_ip(struct app *a, enum ip_query q, const char *text) {
	network_ip(a, q, text);
}

void app_tick(struct app *a, int64_t now, struct acts *out) {
	if (a->sec == SEC_NETWORK)
		network_tick(a, now, out);
}

int app_next_ms(const struct app *a, int64_t now) {
	return a->sec == SEC_NETWORK ? network_next_ms(a, now) : -1;
}
