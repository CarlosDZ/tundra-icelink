#include "wallscene.h"

#include <stdio.h>
#include <string.h>

#include "icewall.h"
#include "profscene.h"
#include "text.h"

#define MID " \xc2\xb7 "
#define ARROW " \xe2\x86\x92 "

static void ws_add(char *out, size_t size, size_t *n, const char *a,
                   const char *b) {
	if (*n >= size || !strcmp(b, "-"))
		return;
	char shown[MODEL_VALUE];
	netmap_name(b, shown, sizeof(shown));
	int w = snprintf(out + *n, size - *n, "%s%s%s%s", *n ? " " : "", a,
	                 a[0] ? " " : "", shown);
	*n = w < 0 ? size : *n + (size_t)w;
}

void wallscene_rule(const struct m_rule *x, char *out, size_t size) {
	size_t n = 0;
	out[0] = '\0';
	ws_add(out, size, &n, "", x->verdict);
	size_t bare = n;
	ws_add(out, size, &n, "", x->proto);
	ws_add(out, size, &n, "port", x->port);
	ws_add(out, size, &n, "from", x->from);
	ws_add(out, size, &n, "to", x->to);
	ws_add(out, size, &n, "on", x->iface);
	if (n == bare)
		ws_add(out, size, &n, "", "all");
}

static void ws_text(const struct m_rule *x, char *out, size_t size, int *attr) {
	char name[MODEL_SSID], rule[RULE_TEXT * 2];
	*attr = 0;
	if (x->kind == RK_ONION) {
		netmap_name(x->svc, name, sizeof(name));
		snprintf(out, size, "onion %s %s" ARROW "%s", name, x->oport,
		         x->target);
	} else if (x->kind == RK_FIXED) {
		snprintf(out, size, "%s %s", x->verdict, x->what);
		*attr = A_DIM;
	} else if (x->kind == RK_DEFAULT) {
		snprintf(out, size, "default %s", x->verdict);
	} else {
		wallscene_rule(x, rule, sizeof(rule));
		netmap_name(x->profile, name, sizeof(name));
		if (!strcmp(x->profile, "-"))
			snprintf(out, size, "%s", rule);
		else
			snprintf(out, size, "%s" MID "only on %s%s", rule, name,
			         x->active ? "" : ", inactive");
		if (!x->active)
			*attr = A_DIM;
	}
}

static int ws_tag(const struct m_rule *x, const char **tag) {
	*tag = NULL;
	if (x->kind == RK_ROOT)
		*tag = "root";
	else if (x->kind == RK_ONION)
		*tag = x->closed ? "closed" : "open";
	else if (x->kind == RK_DEFAULT)
		*tag = !strcmp(x->origin, "added")  ? "from icelink"
		       : !strcmp(x->origin, "file") ? "from the files"
		                                    : "unset";
	if (x->kind == RK_ROOT)
		return FG_YELLOW;
	if (x->kind == RK_ONION && x->closed)
		return FG_RED;
	return FG_DEFAULT;
}

static void ws_column(struct scene *sc, const struct app *a, int col, int x,
                      int w, int top, int bottom) {
	static int rows[WALL_ROWS];
	const struct wallview *v = &a->wall;
	int n = icewall_rows(a, col, rows, WALL_ROWS);
	int cur = icewall_cursor(a, col, rows, n), focus = v->col == col;
	int off = profscene_offset(cur, n, bottom - top), cy = -1;
	scene_zone_add(sc, (struct box){x, 2, w, 1}, ZONE_TAB, col);
	scene_put(sc, x + 2, 2, col == WALL_IN ? "In" : "Out",
	          focus ? A_BOLD : A_DIM, FG_DEFAULT);
	if (!n && a->m.w.known)
		scene_put(sc, x + 2, top, "nothing", A_DIM, FG_DEFAULT);
	for (int i = 0; i < n; i++) {
		int y = top + i - off;
		if (y < top || y >= bottom)
			continue;
		const struct m_rule *r = &a->m.w.r[rows[i]];
		char text[RULE_TEXT * 4];
		const char *tag;
		int attr, fg = ws_tag(r, &tag), on = focus && i == cur;
		ws_text(r, text, sizeof(text), &attr);
		if (on) {
			cy = y;
			attr = (attr & ~A_DIM) | A_BOLD;
		}
		scene_zone_add(sc, (struct box){x, y, w, 1}, ZONE_NODE,
		               col * WALL_ROWS + i);
		int room = w - 4 - (tag ? scene_width(tag) + 1 : 0);
		if (room < 1)
			room = 1;
		size_t fit = text_fit(text, strlen(text), room);
		text[fit] = '\0';
		int end = scene_put(sc, x + 2, y, text, attr, FG_DEFAULT);
		if (tag)
			scene_put(sc, end + 1, y, tag, fg == FG_DEFAULT ? A_DIM : 0, fg);
	}
	if (cy >= 0)
		profscene_cursor(sc, cy, x, w);
}

static void ws_detail(struct scene *sc, const struct app *a, int y) {
	static int rows[WALL_ROWS];
	const struct wallview *v = &a->wall;
	int n = icewall_rows(a, v->col, rows, WALL_ROWS);
	int cur = icewall_cursor(a, v->col, rows, n);
	if (cur < 0)
		return;
	const struct m_rule *x = &a->m.w.r[rows[cur]];
	char text[RULE_TEXT * 2];
	if (x->kind == RK_ROOT)
		snprintf(text, sizeof(text), "from %s", x->file);
	else if (x->kind == RK_ADDED)
		snprintf(text, sizeof(text), "rule %s, added", x->id);
	else if (x->kind == RK_ONION)
		snprintf(text, sizeof(text), "tor brings port %s to %s%s", x->oport,
		         x->target, x->closable ? "" : "; icewall cannot close it");
	else if (x->kind == RK_FIXED)
		snprintf(text, sizeof(text), "always, before the files");
	else
		snprintf(text, sizeof(text), "what goes out when no rule matches");
	scene_put(sc, 1, y, text, A_DIM, FG_DEFAULT);
}

static void ws_value(const struct rdraft *d, int k, char *out, size_t size) {
	if (!strcmp(d->kv[k], "-"))
		snprintf(out, size, "%s", WALL_ANY);
	else
		netmap_name(d->kv[k], out, size);
}

static void ws_editor(struct scene *sc, const struct app *a, int top,
                      int bottom) {
	const struct rdraft *d = &a->wall.d;
	char t[RULE_WORD * 2 + 16];
	if (d->is_new)
		snprintf(t, sizeof(t), "new rule, %s", d->dir);
	else
		snprintf(t, sizeof(t), "rule %s, %s", d->id, d->dir);
	int x = scene_put(sc, 3, 1, t, A_BOLD, FG_DEFAULT);
	if (icewall_dirty(d) && !d->is_new)
		scene_put(sc, x + 1, 1, "changed", A_DIM, FG_YELLOW);
	int xv = 3 + 9 + 2, cy = -1, valw = 0, found = 0;
	for (int k = 0; k < WALL_KEYS; k++) {
		int y = top + k;
		if (y >= bottom)
			break;
		int on = k == d->row;
		if (on)
			cy = y;
		scene_zone_add(sc, (struct box){0, y, sc->w, 1}, ZONE_NODE, k);
		char value[MODEL_VALUE];
		ws_value(d, k, value, sizeof(value));
		scene_put(sc, 3, y, icewall_keys[k], on ? A_BOLD : A_DIM, FG_DEFAULT);
		int end = scene_put(sc, xv, y, value, 0, FG_DEFAULT);
		if (end - xv > valw)
			valw = end - xv;
		if (d->err_key[0] && !strcmp(d->err_key, icewall_keys[k])) {
			scene_put(sc, end + 2, y, d->err, 0, FG_RED);
			found = 1;
		}
	}
	if (d->err[0] && !found)
		scene_put(sc, 3, bottom - 1, d->err, 0, FG_RED);
	if (cy < 0)
		return;
	profscene_cursor(sc, cy, 0, sc->w - 2);
	if (d->mode == WM_CHOOSE) {
		char opts[WALL_OPTIONS][MODEL_VALUE];
		int n = icewall_options(a, d->row, opts, WALL_OPTIONS);
		profscene_list_box(sc, opts, n, d->choice, xv + valw + 2, cy, top,
		                   bottom);
	} else if (d->mode == WM_TEXT) {
		struct box b =
		    profscene_place(sc, xv - 2, cy - 1, sc->w - xv, 3, top, bottom);
		profscene_box(sc, b);
		const char *shown = d->text;
		int room = b.w - 4;
		while (scene_width(shown) > room && *shown)
			shown++;
		scene_put(sc, b.x + 2, b.y + 1, shown, 0, FG_DEFAULT);
	}
}

static const char *ws_footer(const struct app *a, char *buf, size_t size) {
	const struct wallview *v = &a->wall;
	const struct rdraft *d = &v->d;
	if (d->on && d->mode == WM_TEXT)
		return "Enter set" MID "Esc cancel";
	if (d->on && d->mode == WM_CHOOSE)
		return "j k choose" MID "Enter take" MID "Esc cancel";
	if (d->on)
		return "j k move" MID "Enter change" MID "Ctrl+S save" MID "Esc back";
	if (v->order)
		return "Enter apply" MID "Esc cancel";
	static int rows[WALL_ROWS];
	int n = icewall_rows(a, v->col, rows, WALL_ROWS);
	int cur = icewall_cursor(a, v->col, rows, n);
	const struct m_rule *x = cur >= 0 ? &a->m.w.r[rows[cur]] : NULL;
	const char *keys = "n new";
	if (x && x->kind == RK_ADDED)
		keys = "Enter edit" MID "n new" MID "x delete" MID "m place" MID
		       "J K down up";
	else if (x && x->kind == RK_ONION && (x->closed || x->closable))
		keys = x->closed ? "Space open" MID "n new" : "Space close" MID "n new";
	else if (x && x->kind == RK_DEFAULT)
		keys = strcmp(x->verdict, "allow") ? "Space allow" MID "n new"
		                                   : "Space deny" MID "n new";
	snprintf(buf, size, "%s" MID "h l column" MID "Esc menu", keys);
	return buf;
}

void wallscene_build(struct scene *sc, const struct app *a) {
	const struct wallview *v = &a->wall;
	int top = WALLSCENE_TOP, bottom = sc->h - 3;
	char foot[256];
	if (v->d.on) {
		ws_editor(sc, a, top, sc->h - 2);
	} else {
		if (icewall_tor(&a->m))
			scene_put(sc, 1, 1,
			          "tor mode: the rules of the files and the added ones "
			          "do not apply",
			          0, FG_YELLOW);
		int mid = sc->w / 2;
		ws_column(sc, a, WALL_IN, 0, mid - 1, top, bottom);
		ws_column(sc, a, WALL_OUT, mid, sc->w - mid - 1, top, bottom);
		if (!a->m.w.known)
			scene_put(sc, 3, top, "reading the rules", A_DIM, FG_DEFAULT);
		ws_detail(sc, a, sc->h - 3);
		if (v->order) {
			int x = scene_put(sc, 1, sc->h - 2, "place among the added ", A_DIM,
			                  FG_DEFAULT);
			scene_put(sc, x, sc->h - 2, v->text, 0, FG_DEFAULT);
		}
	}
	if (v->msg[0] && !v->order)
		scene_put(sc, 1, sc->h - 2, v->msg, 0,
		          v->msg_err ? FG_RED : FG_DEFAULT);
	scene_put(sc, 1, sc->h - 1, ws_footer(a, foot, sizeof(foot)), A_DIM,
	          FG_DEFAULT);
}
