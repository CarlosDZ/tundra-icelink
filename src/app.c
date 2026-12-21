#include "app.h"

#include <stdio.h>
#include <string.h>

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

static void send(struct acts *out, enum req r, const char *line) {
	act(out, ACT_SEND, r, line);
}

void app_online(struct app *a, struct acts *out) {
	a->m.online = 1;
	send(out, REQ_OTHER, "SUBSCRIBE");
	send(out, REQ_ALERTS, "ALERTS");
	send(out, REQ_STATUS, "STATUS");
}

void app_offline(struct app *a) { model_offline(&a->m); }

static void open_section(struct app *a, int button) {
	a->sel = button;
	a->sec = (enum section)(SEC_NETWORK + button);
}

static void menu_key(struct app *a, const struct key *k, struct acts *out) {
	uint32_t c = k->code;
	int col = a->sel % 2, row = a->sel / 2;
	if (k->mods & ~MOD_SHIFT)
		return;
	if (c >= '1' && c <= '4')
		open_section(a, (int)(c - '1'));
	else if (c == KEY_ENTER)
		open_section(a, a->sel);
	else if (c == KEY_ESC)
		act(out, ACT_QUIT, REQ_OTHER, NULL);
	else if (c == 'h' || c == KEY_LEFT || c == 'l' || c == KEY_RIGHT)
		a->sel = row * 2 + (c == 'l' || c == KEY_RIGHT);
	else if (c == 'k' || c == KEY_UP || c == 'j' || c == KEY_DOWN)
		a->sel = (c == 'j' || c == KEY_DOWN) * 2 + col;
}

void app_key(struct app *a, const struct key *k, int64_t now,
             struct acts *out) {
	(void)now;
	if (k->type == KEY_RELEASE)
		return;
	if (k->code == 'c' && k->mods == MOD_CTRL) {
		act(out, ACT_QUIT, REQ_OTHER, NULL);
		return;
	}
	if (a->sec == SEC_MENU) {
		menu_key(a, k, out);
		return;
	}
	if (k->code == KEY_ESC && !k->mods)
		a->sec = SEC_MENU;
}

void app_click(struct app *a, enum zone_kind kind, int ref, int64_t now,
               struct acts *out) {
	(void)now;
	(void)out;
	if (a->sec == SEC_MENU && kind == ZONE_BUTTON && ref >= 0 && ref < BUTTONS)
		open_section(a, ref);
}

void app_line(struct app *a, const char *line, int64_t now, struct acts *out) {
	(void)now;
	int changed = model_line(&a->m, line);
	if (changed & MODEL_STATUS_STALE)
		send(out, REQ_STATUS, "STATUS");
}
