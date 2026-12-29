#include "torscene.h"

#include <stdio.h>
#include <string.h>

#include "netmap.h"
#include "torfind.h"
#include "tormap.h"
#include "torui.h"

#define TORMAP_CHUNK 65536
#define TORSCENE_LINE_COLORS "accent#88c0d0 text#e5e9f0"
#define TORSCENE_FOCUS_COLORS "focus#ebcb8b"

#define MID " \xc2\xb7 "
#define DOT "\xe2\x97\x8f"
#define RING "\xe2\x97\x8b"
#define LINK " \xe2\x94\x80 "
#define ARROW " \xe2\x86\x92 "

void torscene_status(const struct m_tor *t, char *out, size_t size) {
	size_t n;
	if (!t->known) {
		snprintf(out, size, "tor not known");
		return;
	}
	if (!strcmp(t->state, "starting"))
		n = (size_t)snprintf(out, size, "tor starting %d%%", t->progress);
	else
		n = (size_t)snprintf(out, size, "tor %s", t->state);
	if (n < size && strcmp(t->iface, "-"))
		n += (size_t)snprintf(out + n, size - n, MID "%s", t->iface);
	if (n < size && strcmp(t->bridge, "-"))
		n += (size_t)snprintf(out + n, size - n, MID "bridge %s", t->bridge);
	if (n < size && !strcmp(t->from, "switch"))
		snprintf(out + n, size - n, MID "from the switch");
	else if (n < size && strcmp(t->from, "-"))
		snprintf(out + n, size - n, MID "from the %s", t->from);
}

static void tsc_box(struct scene *sc, struct box b) {
	char blank[256];
	int n = b.w < (int)sizeof(blank) - 1 ? b.w : (int)sizeof(blank) - 1;
	memset(blank, ' ', (size_t)n);
	blank[n] = '\0';
	for (int r = 0; r < b.h; r++)
		scene_put(sc, b.x, b.y + r, blank, 0, FG_DEFAULT);
	struct layer *l = scene_layer(sc, LAYER_TOR_BOX, 0, b.x, b.y);
	scene_rect(sc, l, 25, 25, b.w * 100 - 50, b.h * 100 - 50, 40, "surface",
	           "focus", 2);
	scene_zone_add(sc, b, ZONE_NONE, 0);
}

static struct box tsc_place(const struct scene *sc, int x, int y, int w,
                            int h) {
	if (x + w > sc->w - 1)
		x = sc->w - 1 - w;
	if (y + h > sc->h - 2)
		y = sc->h - 2 - h;
	return (struct box){x < 1 ? 1 : x, y < TORSCENE_TOP ? TORSCENE_TOP : y, w,
	                    h};
}

static const char *tsc_role(const struct app *a, const struct m_circ *c,
                            int i) {
	if (i == 0)
		return strcmp(a->m.t.tor.bridge, "-") ? "bridge" : "guard";
	if (i == c->nhop - 1 && !strcmp(c->purpose, "GENERAL"))
		return "exit";
	return i == c->nhop - 1 ? "last relay" : "middle";
}

static int tsc_relay(const struct app *a, const struct m_circ *c,
                     char (*line)[TOR_TEXT], int *pq) {
	int n = 0, hop = a->tor.hop < c->nhop ? a->tor.hop : c->nhop - 1;
	*pq = -1;
	if (hop < 0 || hop >= TOR_HOPS)
		return 0;
	const struct m_hop *h = &c->hop[hop];
	snprintf(line[n++], TOR_TEXT, "%s, relay %d of %d", tsc_role(a, c, hop),
	         hop + 1, c->nhop);
	snprintf(line[n++], TOR_TEXT, "%s", strcmp(h->name, "-") ? h->name : "");
	snprintf(line[n++], TOR_TEXT, "country %s",
	         strcmp(h->cc, "??") ? h->cc : "unknown");
	snprintf(line[n++], TOR_TEXT, "%s", h->fp);
	const char *guards = a->m.t.tor.guards;
	const char *slash = strchr(guards, '/');
	if (hop == 0 && slash && !strcmp(tsc_role(a, c, hop), "guard"))
		snprintf(line[n++], TOR_TEXT, "%.*s of %s guards usable",
		         (int)(slash - guards), guards, slash + 1);
	if (hop == 0) {
		*pq = n;
		snprintf(line[n++], TOR_TEXT, "%s",
		         c->pq ? "post-quantum entry" : "classic entry");
	}
	return n;
}

static int tsc_path(struct scene *sc, const struct app *a,
                    const struct m_circ *c, int x, int y, int on, int *hopx,
                    int *hopw) {
	char hop[TOR_NICK + 8];
	for (int i = 0; i < c->nhop; i++) {
		if (i)
			x = scene_put(sc, x, y, LINK, A_DIM, FG_DEFAULT);
		if (on && i == a->tor.hop)
			*hopx = x;
		snprintf(hop, sizeof(hop), "%s %s", c->hop[i].cc,
		         strcmp(c->hop[i].name, "-") ? c->hop[i].name : "");
		int lit = on && i == a->tor.hop;
		int end = scene_put(sc, x, y, hop, lit ? A_BOLD : 0, FG_DEFAULT);
		if (lit)
			*hopw = end - x;
		x = end;
	}
	return x;
}

static int tsc_text(struct scene *sc, int x, int y, const char *text,
                    const char *marks) {
	char plain[TOR_TEXT], m[TOR_REASON + 8];
	netmap_name(text, plain, sizeof(plain));
	x = scene_put(sc, x, y, plain, 0, FG_DEFAULT);
	if (!strcmp(marks, "-"))
		return x;
	size_t k = (size_t)snprintf(m, sizeof(m), "[");
	for (const char *p = marks; *p && k + 3 < sizeof(m); p++) {
		if (*p == ',') {
			m[k++] = ',';
			m[k++] = ' ';
		} else {
			m[k++] = *p;
		}
	}
	m[k++] = ']';
	m[k] = '\0';
	return scene_put(sc, x + 1, y, m, 0, FG_RED);
}

struct tsc_layout {
	struct box bridges, map, relay, circ;
	int side, has_map, has_relay;
	struct torscene_map mp;
};

static struct torscene_map tsc_fit(const struct app *a, struct box b) {
	struct torscene_map mp = {0};
	int rows = b.h - 4, cols = b.w - 4;
	if (!a->map || a->nmap < 1 || rows < 4 || cols < 24)
		return mp;
	const struct tormap *m = NULL;
	for (int i = 0; i < a->nmap; i++) {
		const struct tormap *t = &a->map[i];
		int h = tormap_rows(t);
		if (t->w > 0 && t->h > 0 && h <= rows && h * t->w * 2 / t->h <= cols)
			m = t;
	}
	if (!m || !m->b64.n)
		return mp;
	mp.h = tormap_rows(m);
	mp.w = mp.h * m->w * 2 / m->h;
	mp.on = mp.h >= 4;
	mp.m = m;
	mp.x = b.x + (b.w - mp.w) / 2;
	mp.y = b.y + 2 + (rows - mp.h) / 2;
	return mp;
}

static struct tsc_layout tsc_layout(const struct scene *sc,
                                    const struct app *a) {
	struct tsc_layout L = {0};
	int y0 = SCENE_SUB, end = sc->h - 2, x0 = 1, x1 = sc->w - 1;
	L.side = sc->w >= TORSCENE_TWO;
	L.has_relay = sc->w >= TORSCENE_THREE;
	if (L.side) {
		L.bridges = (struct box){x0, y0, TORSCENE_SIDE, end - y0};
		x0 += TORSCENE_SIDE;
	}
	if (L.has_relay) {
		L.relay = (struct box){x1 - TORSCENE_RELAY, y0, TORSCENE_RELAY, end - y0};
		x1 -= TORSCENE_RELAY;
	}
	int n = a->m.t.ncirc < 3 ? 3 : a->m.t.ncirc < 6 ? a->m.t.ncirc : 6;
	int circ_min = 4 + 2 * n + (L.side ? 0 : 2) + (L.has_relay ? 0 : 2);
	struct box room = {x0, y0, x1 - x0, end - y0 - circ_min};
	L.mp = tsc_fit(a, room);
	if (L.mp.on) {
		L.has_map = 1;
		L.map = (struct box){x0, y0, x1 - x0, L.mp.h + 4};
		L.mp.y = y0 + 3;
	}
	int cy = L.has_map ? L.map.y + L.map.h : y0;
	L.circ = (struct box){x0, cy, x1 - x0, end - cy};
	return L;
}

struct torscene_map torscene_layout(const struct scene *sc,
                                    const struct app *a) {
	return tsc_layout(sc, a).mp;
}

static void tsc_bridges(struct scene *sc, const struct app *a, struct box b) {
	static const char *const title = "Bridges";
	const struct torview *v = &a->tor;
	int act = torui_bridge(a);
	struct layer *l = scene_panel(sc, LAYER_TOR_PBRIDGE, b, v->bfocus);
	scene_tabs(sc, l, b.x + 2, b.y + 1, &title, 1, 0, 0);
	for (int i = 0; i < TORUI_BRIDGES && 3 + i < b.h - 1; i++) {
		int ry = b.y + 3 + i, on = i == act, cur = v->bfocus && i == v->bsel;
		struct box r = {b.x + 2, ry, b.w - 4, 1};
		if (cur)
			scene_bar(sc, l, r, 1);
		int x = scene_put(sc, b.x + 3, ry, on ? DOT : RING, on ? 0 : A_DIM,
		                  on && !cur ? FG_GREEN : FG_DEFAULT);
		scene_put(sc, x + 1, ry, torui_bridges[i], on || cur ? A_BOLD : 0,
		          FG_DEFAULT);
		scene_zone_add(sc, r, ZONE_OPTION, i);
	}
}

static int tsc_bridge_chips(struct scene *sc, struct layer *l,
                            const struct app *a, int x, int y, int right) {
	const struct torview *v = &a->tor;
	int act = torui_bridge(a);
	struct chip c[TORUI_BRIDGES];
	for (int i = 0; i < TORUI_BRIDGES; i++) {
		c[i] = (struct chip){"", torui_bridges[i], NULL,
		                     i == act ? FG_GREEN : FG_DEFAULT, FG_DEFAULT};
		if (i == act) {
			c[i].fill = "accent";
			c[i].chosen_fg = FG_INK;
		}
	}
	x = scene_put(sc, x, y, "bridge", A_DIM, FG_DEFAULT) + 2;
	return scene_chips(sc, l, x, y, right, c, TORUI_BRIDGES,
	                   v->bfocus ? v->bsel : act, 0);
}

static void tsc_relay_panel(struct scene *sc, const struct app *a,
                            const struct m_circ *c, struct box b) {
	static const char *const title = "Relay";
	struct layer *l = scene_panel(sc, LAYER_TOR_PRELAY, b, 0);
	scene_tabs(sc, l, b.x + 2, b.y + 1, &title, 1, 0, 0);
	if (!c || a->tor.step != TV_NONE || a->tor.searching)
		return;
	char line[7][TOR_TEXT];
	int pq, n = tsc_relay(a, c, line, &pq);
	for (int i = 0; i < n && 3 + i < b.h - 3; i++) {
		line[i][text_fit(line[i], strlen(line[i]), b.w - 6)] = '\0';
		int fg = i != pq ? FG_DEFAULT : c->pq ? FG_GREEN : FG_YELLOW;
		scene_put(sc, b.x + 3, b.y + 3 + i, line[i],
		          i == 0 ? A_BOLD : i == 3 ? A_DIM : 0, fg);
	}
	const struct button bt[] = {
	    {"h", "\xe2\x80\xb9", 'h', 0, BOX_PLAIN, ZONE_NONE, 0},
	    {"l", "\xe2\x80\xba", 'l', 0, BOX_PLAIN, ZONE_NONE, 0}};
	struct layer *bl = scene_layer(sc, LAYER_TOR_RELAYBT, 0, 0, b.y + b.h - 2);
	scene_buttons(sc, bl, b.x + 3, b.y + b.h - 2, b.x + b.w - 3, bt, 2);
}

static void tsc_relay_line(struct scene *sc, const struct app *a,
                           const struct m_circ *c, int x, int y, int room) {
	char line[7][TOR_TEXT], text[TOR_TEXT * 3 + 16];
	int pq, n = tsc_relay(a, c, line, &pq);
	if (n < 3)
		return;
	snprintf(text, sizeof(text), "%s" MID "%s" MID "%s", line[0], line[1],
	         line[2]);
	text[text_fit(text, strlen(text), room)] = '\0';
	int e = scene_put(sc, x, y, text, 0, FG_DEFAULT);
	if (pq >= 0 && e + 3 + scene_width(line[pq]) <= x + room)
		scene_put(sc, scene_put(sc, e, y, MID, A_DIM, FG_DEFAULT), y,
		          line[pq], 0, c->pq ? FG_GREEN : FG_YELLOW);
}

static void tsc_circuits(struct scene *sc, const struct app *a,
                         const struct tsc_layout *L) {
	static const char *const title = "Circuits";
	const struct torstate *t = &a->m.t;
	struct box b = L->circ;
	struct layer *pl = scene_panel(sc, LAYER_TOR_PCIRC, b, !a->tor.bfocus);
	int tx = scene_tabs(sc, pl, b.x + 2, b.y + 1, &title, 1, 0, 0);
	const struct button bt[] = {
	    {"/", "search", '/', 0, BOX_PLAIN, ZONE_NONE, 0},
	    {"n", "new identity", 'n', 0, BOX_PLAIN, ZONE_NONE, 0},
	    {"b", "get bridges", 'b', 0, BOX_PLAIN, ZONE_NONE, 0}};
	int bw = 0;
	for (int i = 0; i < 3; i++)
		bw += scene_button_width(&bt[i]) + (i ? 2 : 0);
	int right = b.x + b.w - 3;
	if (right - bw > tx + 2) {
		struct layer *bl = scene_layer(sc, LAYER_TOR_ACTS, 0, 0, b.y + 1);
		scene_buttons(sc, bl, right - bw, b.y + 1, right, bt, 3);
	}
	int top = b.y + 3, bottom = b.y + b.h - 1;
	if (!L->side) {
		struct layer *cl = scene_layer(sc, LAYER_TOR_CHIPS, 0, 0, 0);
		tsc_bridge_chips(sc, cl, a, b.x + 3, top, right);
		top += 2;
	}
	int line = L->has_relay ? -1 : bottom - 1;
	if (line >= 0)
		bottom = line - 1;
	int cur = torui_cursor(a), avail = (bottom - top + 1) / 2, off = 0;
	if (!t->ncirc) {
		scene_put(sc, b.x + 3, top, "no circuits", A_DIM, FG_DEFAULT);
		return;
	}
	if (t->ncirc > avail && cur >= 0) {
		off = cur - avail / 2;
		if (off < 0)
			off = 0;
		if (off > t->ncirc - avail)
			off = t->ncirc - avail;
	}
	int cy = -1, hx = -1, hw = 0, in = b.x + 2;
	for (int i = off; i < t->ncirc && i < TOR_CIRCUITS && i - off < avail;
	     i++) {
		const struct m_circ *c = torui_circ(a, i);
		int y = top + 2 * (i - off), on = i == cur;
		if (on)
			cy = y;
		scene_zone_add(sc, (struct box){b.x, y, b.w, 1}, ZONE_NODE, i);
		scene_put(sc, in + 1, y, c->id, on ? A_BOLD : A_DIM, FG_DEFAULT);
		scene_put(sc, in + 6, y, c->state, A_DIM,
		          strcmp(c->state, "BUILT") ? FG_YELLOW : FG_DEFAULT);
		int x = tsc_path(sc, a, c, in + 15, y, on, &hx, &hw) + 3;
		int has_p = strcmp(c->program, "-") != 0;
		int has_t = strcmp(c->target, "-") != 0;
		if (has_p)
			x = tsc_text(sc, x, y, c->program, c->program_marks);
		if (has_p && has_t)
			x = scene_put(sc, x, y, ARROW, 0, FG_DEFAULT);
		if (has_t)
			tsc_text(sc, x, y, c->target, c->target_marks);
		if (!has_p && !has_t)
			scene_put(sc, x, y, c->purpose, 0, FG_DEFAULT);
	}
	if (cy < 0 || cur < 0 || cur >= TOR_CIRCUITS)
		return;
	struct layer *l = scene_layer(sc, LAYER_TOR_CUR, 0, 0, cy);
	scene_box(sc, l, (struct box){in, cy, b.w - 4, 1},
	          a->tor.bfocus ? BOX_PLAIN : BOX_FOCUS);
	if (hx >= 0 && hw > 0)
		scene_box(sc, l, (struct box){hx, cy, hw, 1}, BOX_PICK);
	if (line >= 0 && a->tor.step == TV_NONE && !a->tor.searching)
		tsc_relay_line(sc, a, torui_circ(a, cur), in + 1, line, b.w - 6);
}

static void tsc_canvas(struct scene *sc, struct layer *l,
                       const struct torscene_map *mp, int id, int serial,
                       const unsigned char *pix, const char *colors,
                       const struct tormap *m, int alpha) {
	struct scene_image im = {.id = id,
	                         .serial = serial,
	                         .kind = IMG_CANVAS,
	                         .w = m->w,
	                         .h = m->h,
	                         .pix = pix,
	                         .colors = colors};
	scene_image(sc, &im);
	scene_draw(sc, l, id, 0, 0, mp->w * 100, mp->h * 100, alpha);
}

static void tsc_map(struct scene *sc, const struct app *a,
                    const struct torscene_map *mp) {
	const struct tormap *m = mp->m;
	const struct torstate *t = &a->m.t;
	int n = t->ncirc < TOR_CIRCUITS ? t->ncirc : TOR_CIRCUITS;
	size_t one = (size_t)m->w * (size_t)m->h;
	struct scene_image map = {
	    .id = TORSCENE_MAP,
	    .serial = m->w,
	    .kind = IMG_DATA,
	    .b64 = m->b64.s,
	    .total = m->b64.n,
	    .stride = TORMAP_CHUNK,
	    .nchunk = (int)((m->b64.n + TORMAP_CHUNK - 1) / TORMAP_CHUNK)};
	scene_image(sc, &map);
	struct layer *l = scene_layer(sc, LAYER_TOR_MAP, 0, mp->x, mp->y);
	scene_draw(sc, l, TORSCENE_MAP, 0, 0, mp->w * 100, mp->h * 100, 0);
	unsigned char *pix = scene_pixels(sc, one * (size_t)(n + 1));
	if (!pix)
		return;
	int cur = torui_cursor(a), k = 0;
	struct layer *dim = NULL;
	for (int i = 0; i < n; i++) {
		if (i == cur)
			continue;
		if (k <= TORSCENE_OWN)
			dim = scene_layer(
			    sc, k < TORSCENE_OWN ? LAYER_TOR_ONE + k : LAYER_TOR_REST, 0,
			    mp->x, mp->y);
		k++;
		unsigned char *p = pix + one * (size_t)i;
		uint32_t hash = tormap_paint(m, torui_circ(a, i), p);
		tsc_canvas(sc, dim, mp, TORSCENE_CIRC + i, (int)hash, p,
		           TORSCENE_LINE_COLORS, m, TORSCENE_DIM);
	}
	const struct m_circ *c = torui_circ(a, cur);
	if (!c || cur >= n)
		return;
	struct layer *sel = scene_layer(sc, LAYER_TOR_SEL, 0, mp->x, mp->y);
	unsigned char *p = pix + one * (size_t)cur;
	uint32_t hash = tormap_paint(m, c, p);
	tsc_canvas(sc, sel, mp, TORSCENE_CIRC + cur, (int)hash, p,
	           TORSCENE_LINE_COLORS, m, 0);
	int x, y;
	if (a->tor.hop >= c->nhop || a->tor.hop < 0 ||
	    tormap_point(m, c->hop[a->tor.hop].cc, &x, &y) < 0)
		return;
	unsigned char *f = pix + one * (size_t)n;
	tormap_dot(f, m->w, m->h, x, y, 2, 1);
	tsc_canvas(sc, sel, mp, TORSCENE_FOCUS, x * 4096 + y + 1, f,
	           TORSCENE_FOCUS_COLORS, m, 0);
}

static void tsc_choose(struct scene *sc, const char *title,
                       char (*opts)[TOR_NAME], int n, int choice,
                       const char *mark) {
	int w = scene_width(title);
	for (int i = 0; i < n; i++) {
		int lw = scene_width(opts[i]) + (i == 0 && mark ? 9 : 0);
		if (lw > w)
			w = lw;
	}
	struct box b =
	    tsc_place(sc, (sc->w - w - 6) / 2, TORSCENE_TOP + 2, w + 6, n + 3);
	tsc_box(sc, b);
	scene_put(sc, b.x + 2, b.y + 1, title, A_BOLD, FG_DEFAULT);
	for (int i = 0; i < n; i++) {
		int y = b.y + 2 + i;
		scene_put(sc, b.x + 2, y, i == choice ? ">" : " ", A_BOLD, FG_DEFAULT);
		int x = scene_put(sc, b.x + 4, y, opts[i], i == choice ? A_BOLD : 0,
		                  FG_DEFAULT);
		if (i == 0 && mark)
			scene_put(sc, x + 1, y, mark, A_DIM, FG_DEFAULT);
	}
}

static void tsc_moat(struct scene *sc, const struct app *a) {
	const struct torview *v = &a->tor;
	char opts[MODEL_PROFILES][TOR_NAME];
	if (v->step == TV_KIND) {
		int n = 0;
		for (; n < TORUI_KINDS; n++)
			snprintf(opts[n], TOR_NAME, "%s", torui_kinds[n]);
		tsc_choose(sc, "bridges of", opts, n, v->choice, NULL);
	} else if (v->step == TV_PROFILE) {
		int n = torui_profiles(a, opts, MODEL_PROFILES);
		int act = 0;
		for (int i = 0; i < a->m.nif && i < MODEL_IFACES; i++)
			act |= n && !strcmp(a->m.ifs[i].profile, opts[0]) &&
			       !strcmp(a->m.ifs[i].state, "connected");
		tsc_choose(sc, "saved in", opts, n, v->choice, act ? "active" : NULL);
	} else if (v->step == TV_ANSWER) {
		int w = 44, h = 12;
		struct box b = tsc_place(sc, (sc->w - w) / 2, TORSCENE_TOP + 1, w, h);
		tsc_box(sc, b);
		const struct m_captcha *cap = &a->m.t.cap;
		struct scene_image im = {.id = TORSCENE_CAPTCHA,
		                         .serial = cap->serial,
		                         .kind = IMG_DATA,
		                         .b64 = cap->b64,
		                         .len = cap->len,
		                         .nchunk = cap->got,
		                         .stride = TOR_CHUNK};
		scene_image(sc, &im);
		struct layer *l = scene_layer(sc, LAYER_TOR_BOX + 1, 1, b.x, b.y);
		scene_draw(sc, l, TORSCENE_CAPTCHA, 200, 100, (w - 4) * 100, 700, 0);
		char text[TORV_ANSWER + 16];
		snprintf(text, sizeof(text), "answer %s", v->answer);
		scene_put(sc, b.x + 2, b.y + h - 2, text, 0, FG_DEFAULT);
	}
}

static const char *tsc_footer(const struct app *a) {
	const struct torview *v = &a->tor;
	if (v->step == TV_KIND || v->step == TV_PROFILE)
		return "j k choose" MID "Enter take" MID "Esc cancel";
	if (v->step == TV_ANSWER)
		return "Enter send" MID "Esc cancel";
	if (v->step == TV_WAIT)
		return "Esc cancel";
	if (v->searching)
		return "Enter keep" MID "Esc go back";
	return "j k circuit" MID "h l relay" MID "/ search" MID "n new identity" MID
	       "b bridges" MID "Esc menu" MID "q quit";
}

static int tsc_status_fg(const struct m_tor *t) {
	if (!strcmp(t->state, "on"))
		return FG_GREEN;
	if (!strcmp(t->state, "starting"))
		return FG_YELLOW;
	return FG_DEFAULT;
}

void torscene_build(struct scene *sc, const struct app *a) {
	char status[TORV_MSG];
	torscene_status(&a->m.t.tor, status, sizeof(status));
	int room = sc->w - 2 - (6 + scene_width("icelink" MID "Tor") + 3);
	if (scene_width(status) > room) {
		char *cut = strstr(status, MID);
		if (cut)
			*cut = '\0';
	}
	if (a->m.online && scene_width(status) <= room)
		scene_right(sc, SCENE_HEAD, status, A_BOLD,
		            tsc_status_fg(&a->m.t.tor));
	struct tsc_layout L = tsc_layout(sc, a);
	if (L.circ.h < 5) {
		scene_put(sc, 1, SCENE_SUB, "too small", A_DIM, FG_DEFAULT);
		return;
	}
	if (L.side)
		tsc_bridges(sc, a, L.bridges);
	if (L.has_map) {
		static const char *const title = "Map";
		struct layer *ml = scene_panel(sc, LAYER_TOR_PMAP, L.map, 0);
		scene_tabs(sc, ml, L.map.x + 2, L.map.y + 1, &title, 1, 0, 0);
	}
	if (L.has_relay)
		tsc_relay_panel(sc, a, torui_circ(a, torui_cursor(a)), L.relay);
	if (L.has_map)
		tsc_map(sc, a, &L.mp);
	tsc_circuits(sc, a, &L);
	tsc_moat(sc, a);
	if (a->tor.searching) {
		char text[TORV_SEARCH + 4];
		snprintf(text, sizeof(text), "/%s", a->tor.search);
		scene_put(sc, 1, sc->h - 2, text, A_BOLD, FG_DEFAULT);
	} else if (a->tor.msg[0]) {
		scene_put(sc, 1, sc->h - 2, a->tor.msg, 0,
		          a->tor.msg_err ? FG_RED : FG_DEFAULT);
	}
	scene_put(sc, 1, sc->h - 1, tsc_footer(a), A_DIM, FG_DEFAULT);
}
