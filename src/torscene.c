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

static void tsc_card(struct scene *sc, const struct app *a,
                     const struct m_circ *c, int x, int y) {
	char line[7][TOR_TEXT];
	int n = 0, w = 0, hop = a->tor.hop < c->nhop ? a->tor.hop : c->nhop - 1;
	if (hop < 0 || hop >= TOR_HOPS)
		return;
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
	if (hop == 0)
		snprintf(line[n++], TOR_TEXT, "%s",
		         c->pq ? "post-quantum entry" : "classic entry");
	for (int i = 0; i < n; i++) {
		int lw = scene_width(line[i]);
		if (lw > w)
			w = lw;
	}
	struct box b = tsc_place(sc, x, y, w + 4, n + 2);
	char blank[256];
	int bw = b.w < (int)sizeof(blank) - 1 ? b.w : (int)sizeof(blank) - 1;
	memset(blank, ' ', (size_t)bw);
	blank[bw] = '\0';
	for (int r = 0; r < b.h; r++)
		scene_put(sc, b.x, b.y + r, blank, 0, FG_DEFAULT);
	struct layer *l = scene_layer(sc, LAYER_TOR_CARD, 0, b.x, b.y);
	scene_rect(sc, l, 25, 25, b.w * 100 - 50, b.h * 100 - 50, 40, "surface",
	           "border", 1);
	for (int i = 0; i < n; i++)
		scene_put(sc, b.x + 2, b.y + 1 + i, line[i], i ? 0 : A_BOLD,
		          i == n - 1 && hop == 0 && c->pq ? FG_GREEN : FG_DEFAULT);
}

static int tsc_path(struct scene *sc, const struct app *a,
                    const struct m_circ *c, int x, int y, int on, int *hopx) {
	char hop[TOR_NICK + 8];
	for (int i = 0; i < c->nhop; i++) {
		if (i)
			x = scene_put(sc, x, y, LINK, A_DIM, FG_DEFAULT);
		if (on && i == a->tor.hop)
			*hopx = x;
		snprintf(hop, sizeof(hop), "%s %s", c->hop[i].cc,
		         strcmp(c->hop[i].name, "-") ? c->hop[i].name : "");
		x = scene_put(sc, x, y, hop, on && i == a->tor.hop ? A_BOLD : 0,
		              on ? FG_DEFAULT : FG_DEFAULT);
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

static void tsc_list(struct scene *sc, const struct app *a, int top, int bottom,
                     const struct torscene_map *mp) {
	const struct torstate *t = &a->m.t;
	int cur = torui_cursor(a), avail = bottom - top, off = 0;
	if (!t->ncirc) {
		scene_put(sc, 3, top, "no circuits", A_DIM, FG_DEFAULT);
		return;
	}
	if (t->ncirc > avail && cur >= 0) {
		off = cur - avail / 2;
		if (off < 0)
			off = 0;
		if (off > t->ncirc - avail)
			off = t->ncirc - avail;
	}
	int cy = -1, hx = -1;
	for (int i = off; i < t->ncirc && i < TOR_CIRCUITS && i - off < avail;
	     i++) {
		const struct m_circ *c = torui_circ(a, i);
		int y = top + i - off, on = i == cur;
		if (on)
			cy = y;
		scene_zone_add(sc, (struct box){0, y, sc->w, 1}, ZONE_NODE, i);
		scene_put(sc, 3, y, c->id, on ? A_BOLD : A_DIM, FG_DEFAULT);
		scene_put(sc, 9, y, c->state, A_DIM,
		          strcmp(c->state, "BUILT") ? FG_YELLOW : FG_DEFAULT);
		int x = tsc_path(sc, a, c, 19, y, on, &hx) + 3;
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
	scene_rect(sc, l, 50, 10, (sc->w - 2) * 100, 80, 30, "surface", "focus", 2);
	int below = top + (t->ncirc - off < avail ? t->ncirc - off : avail) + 1;
	int cx = hx, cyy = below < bottom - 3 ? below : cy + 1;
	if (mp->on && sc->w - (mp->x + mp->w + 3) >= 30) {
		cx = mp->x + mp->w + 3;
		cyy = mp->y;
	}
	if (a->tor.step == TV_NONE && !a->tor.searching && hx >= 0)
		tsc_card(sc, a, torui_circ(a, cur), cx, cyy);
}

struct torscene_map torscene_layout(const struct scene *sc,
                                    const struct app *a) {
	struct torscene_map mp = {0};
	const struct tormap *m = a->map;
	if (!m || m->w < 1 || m->h < 1 || !m->b64.n || sc->h < 18 || sc->w < 40)
		return mp;
	mp.h = (sc->h - TORSCENE_TOP - 3) / 2;
	if (mp.h > 16)
		mp.h = 16;
	mp.w = mp.h * m->w * 2 / m->h;
	if (mp.w > sc->w - 2) {
		mp.w = sc->w - 2;
		mp.h = mp.w * m->h / (2 * m->w);
	}
	mp.on = mp.h >= 4;
	mp.x = 1;
	mp.y = TORSCENE_TOP;
	return mp;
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
	const struct tormap *m = a->map;
	const struct torstate *t = &a->m.t;
	int n = t->ncirc < TOR_CIRCUITS ? t->ncirc : TOR_CIRCUITS;
	size_t one = (size_t)m->w * (size_t)m->h;
	struct scene_image map = {
	    .id = TORSCENE_MAP,
	    .serial = 1,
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
	       "b bridges" MID "Esc menu";
}

void torscene_build(struct scene *sc, const struct app *a) {
	char status[TORV_MSG];
	torscene_status(&a->m.t.tor, status, sizeof(status));
	scene_put(sc, 1, 1, status, A_BOLD,
	          !strcmp(a->m.t.tor.state, "on") ? FG_GREEN : FG_DEFAULT);
	struct torscene_map mp = torscene_layout(sc, a);
	if (mp.on)
		tsc_map(sc, a, &mp);
	tsc_list(sc, a, mp.on ? mp.y + mp.h + 1 : TORSCENE_TOP, sc->h - 2, &mp);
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
