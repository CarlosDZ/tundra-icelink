#include "scene.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "netscene.h"
#include "profscene.h"
#include "text.h"
#include "torscene.h"
#include "wallscene.h"
#include "width.h"

static const char *const button_name[BUTTONS] = {"Network", "Profiles", "Tor",
                                                 "Icewall"};

static int sc_reset(struct scene *sc, int w, int h) {
	size_t n = (size_t)(w > 0 ? w : 0) * (size_t)(h > 0 ? h : 0);
	if (n > sc->cap) {
		struct cell *c = realloc(sc->cells, n * sizeof(*c));
		if (!c) {
			sc->oom = 1;
			return -1;
		}
		sc->cells = c;
		sc->cap = n;
	}
	sc->w = w;
	sc->h = h;
	for (size_t i = 0; i < n; i++)
		sc->cells[i] = (struct cell){" ", 0, FG_DEFAULT, 0};
	sc->nl = sc->ns = sc->nz = sc->nim = sc->oom = 0;
	sc->next_ms = -1;
	return 0;
}

void scene_free(struct scene *sc) {
	free(sc->cells);
	free(sc->pix);
	memset(sc, 0, sizeof(*sc));
}

int scene_put(struct scene *sc, int x, int y, const char *s, int attr, int fg) {
	if (y < 0 || y >= sc->h)
		return x;
	size_t n = strlen(s);
	for (size_t i = 0; i < n;) {
		uint32_t cp;
		size_t len = utf8_decode(s + i, n - i, &cp);
		int cw = width_of(cp);
		if (cp < 0x20 || (cp >= 0x7f && cp < 0xa0)) {
			cp = 0xfffd;
			cw = 1;
		}
		if (cw == 0 || x + cw > sc->w) {
			i += len;
			if (cw)
				break;
			continue;
		}
		if (x >= 0) {
			struct cell *c = &sc->cells[y * sc->w + x];
			size_t k = utf8_encode(cp, c->ch);
			c->ch[k] = '\0';
			c->attr = (unsigned char)attr;
			c->fg = (unsigned char)fg;
			c->cont = 0;
			if (cw == 2) {
				struct cell *d = c + 1;
				d->ch[0] = '\0';
				d->attr = (unsigned char)attr;
				d->fg = (unsigned char)fg;
				d->cont = 1;
			}
		}
		x += cw;
		i += len;
	}
	return x;
}

int scene_width(const char *s) { return text_width(s, strlen(s)); }

void scene_right(struct scene *sc, int y, const char *s, int attr, int fg) {
	scene_put(sc, sc->w - 1 - scene_width(s), y, s, attr, fg);
}

struct layer *scene_layer(struct scene *sc, int id, int above, int col,
                          int row) {
	if (sc->nl == SCENE_LAYERS)
		return NULL;
	struct layer *l = &sc->l[sc->nl++];
	*l = (struct layer){id, above, row, col, sc->ns, 0};
	return l;
}

void scene_rect(struct scene *sc, struct layer *l, int x, int y, int w, int h,
                int radius, const char *fill, const char *line, int px) {
	if (!l || sc->ns == SCENE_SHAPES || l != &sc->l[sc->nl - 1])
		return;
	sc->s[sc->ns++] = (struct shape){.kind = SH_RECT,
	                                 .x = x,
	                                 .y = y,
	                                 .w = w,
	                                 .h = h,
	                                 .radius = radius,
	                                 .px = px,
	                                 .fill = fill,
	                                 .line = line};
	l->n++;
}

void scene_draw(struct scene *sc, struct layer *l, int image, int x, int y,
                int w, int h, int alpha) {
	if (!l || sc->ns == SCENE_SHAPES)
		return;
	sc->s[sc->ns++] = (struct shape){.kind = SH_DRAW,
	                                 .x = x,
	                                 .y = y,
	                                 .w = w,
	                                 .h = h,
	                                 .image = image,
	                                 .alpha = alpha};
	l->n++;
}

void scene_pill(struct scene *sc, struct layer *l, struct box b,
                const char *fill, const char *line, int px) {
	if (!l)
		return;
	int x = (b.x - l->col) * 100 - SCENE_MX, y = (b.y - l->row) * 100 - 15;
	scene_rect(sc, l, x, y, b.w * 100 + 2 * SCENE_MX, b.h * 100 + 30,
	           SCENE_RADIUS, fill, line, px);
}

int scene_pen_fits(struct pen *p, int w) {
	if (p->full)
		return 0;
	if (p->x + w <= p->right)
		return 1;
	if (p->x <= p->right)
		scene_put(p->sc, p->x, p->y, "\xe2\x80\xa6", A_DIM, FG_DEFAULT);
	p->full = 1;
	return 0;
}

void scene_pen_text(struct pen *p, const char *s, int attr, int fg) {
	int room = p->right - p->x;
	if (!p->full && scene_width(s) > room && room >= SCENE_CUT) {
		char t[256];
		snprintf(t, sizeof(t), "%s", s);
		t[text_fit(t, strlen(t), room - 1)] = '\0';
		int e = scene_put(p->sc, p->x, p->y, t, attr, fg);
		scene_put(p->sc, e, p->y, "\xe2\x80\xa6", A_DIM, FG_DEFAULT);
		p->full = 1;
		return;
	}
	if (scene_pen_fits(p, scene_width(s)))
		p->x = scene_put(p->sc, p->x, p->y, s, attr, fg) + 1;
}

void scene_pen_chip(struct pen *p, const char *num, const char *s,
                    const char *fill, const char *line, int attr, int fg) {
	int nw = num[0] ? scene_width(num) + 1 : 0, w = nw + scene_width(s);
	if (!scene_pen_fits(p, w + 1))
		return;
	scene_pill(p->sc, p->l, (struct box){p->x, p->y, w, 1}, fill, line,
	           line ? 1 : 0);
	if (num[0])
		scene_put(p->sc, p->x, p->y, num, A_DIM, FG_DEFAULT);
	p->x = scene_put(p->sc, p->x + nw, p->y, s, attr, fg) + 2;
}

struct layer *scene_panel(struct scene *sc, int id, struct box b, int focus) {
	struct layer *l = scene_layer(sc, id, 0, b.x, b.y);
	scene_rect(sc, l, 25, 25, b.w * 100 - 50, b.h * 100 - 50,
	           2 * SCENE_RADIUS, "surface", focus ? "focus" : "border",
	           focus ? 2 : 1);
	scene_zone_add(sc, b, ZONE_NONE, 0);
	return l;
}

int scene_tabs(struct scene *sc, struct layer *l, int x, int y,
               const char *const *tabs, int n, int cur, int zones) {
	for (int i = 0; i < n; i++) {
		int w = scene_width(tabs[i]);
		if (i == cur)
			scene_pill(sc, l, (struct box){x, y, w, 1}, "focus", NULL, 0);
		scene_put(sc, x, y, tabs[i], i == cur ? A_BOLD : 0, FG_DEFAULT);
		if (zones)
			scene_zone_add(sc, (struct box){x - 1, y, w + 2, 1}, ZONE_TAB, i);
		x += w + 3;
	}
	return x - 3;
}

void scene_bar(struct scene *sc, struct layer *l, struct box b, int focus) {
	if (!l)
		return;
	int x = (b.x - l->col) * 100 - SCENE_MX, y = (b.y - l->row) * 100 + 4;
	scene_rect(sc, l, x, y, b.w * 100 + 2 * SCENE_MX, b.h * 100 - 8,
	           SCENE_RADIUS, focus ? "focus" : "border", NULL, 0);
}

static int chip_width(const struct chip *c) {
	int w = scene_width(c->text);
	if (c->num && c->num[0])
		w += scene_width(c->num) + 1;
	return w;
}

int scene_chips(struct scene *sc, struct layer *l, int x, int y, int right,
                const struct chip *c, int n, int cur, int ref0) {
	int w[SCENE_CHIPS], total = 0;
	if (n > SCENE_CHIPS)
		n = SCENE_CHIPS;
	for (int i = 0; i < n; i++)
		total += w[i] = chip_width(&c[i]) + 3;
	int first = 0, room = right - x;
	if (total > room) {
		room -= 4;
		first = cur < 0 || cur >= n ? 0 : cur;
		for (int used = w[first]; first > 0 && used + w[first - 1] <= room;)
			used += w[--first];
	}
	int cx = x;
	if (first > 0)
		cx = scene_put(sc, cx, y, "\xe2\x80\xb9", A_DIM, FG_DEFAULT) + 1;
	int i = first;
	for (; i < n && cx + w[i] - 1 <= x + room; i++) {
		int on = i == cur, tw = w[i] - 3, tx = cx + 1;
		if (on)
			scene_pill(sc, l, (struct box){tx, y, tw, 1},
			           c[i].fill ? c[i].fill : "focus", NULL, 0);
		if (c[i].num && c[i].num[0])
			tx = scene_put(sc, tx, y, c[i].num, on ? 0 : A_DIM,
			               on ? c[i].chosen_fg : FG_DEFAULT) +
			     1;
		scene_put(sc, tx, y, c[i].text, on ? A_BOLD : 0,
		          on ? c[i].chosen_fg : c[i].fg);
		scene_zone_add(sc, (struct box){cx, y, w[i] - 1, 1}, ZONE_OPTION,
		               ref0 + i);
		cx += w[i];
	}
	if (i < n)
		cx = scene_put(sc, cx, y, "\xe2\x80\xba", A_DIM, FG_DEFAULT) + 1;
	return cx;
}

void scene_box(struct scene *sc, struct layer *l, struct box b,
               enum box_look look) {
	if (!l)
		return;
	int x = (b.x - l->col) * 100 - SCENE_MX, y = (b.y - l->row) * 100 - SCENE_MY;
	int w = b.w * 100 + 2 * SCENE_MX, h = b.h * 100 + 2 * SCENE_MY;
	switch (look) {
	case BOX_PLAIN:
		scene_rect(sc, l, x, y, w, h, SCENE_RADIUS, "surface", "border", 1);
		break;
	case BOX_FOCUS:
		scene_rect(sc, l, x, y, w, h, SCENE_RADIUS, "surface", "focus", 2);
		break;
	case BOX_ON:
		scene_rect(sc, l, x, y, w, h, SCENE_RADIUS, "surface", "dim", 1);
		break;
	case BOX_OFF:
		scene_rect(sc, l, x, y, w, h, SCENE_RADIUS, NULL, "border", 1);
		break;
	case BOX_PICK:
		scene_pill(sc, l, b, "focus", NULL, 0);
		break;
	}
}

int scene_button_width(const struct button *b) {
	int w = scene_width(b->label);
	if (b->key && b->key[0])
		w += scene_width(b->key) + (b->label[0] ? 1 : 0);
	return w;
}

int scene_button(struct scene *sc, struct layer *l, int x, int y,
                 const struct button *b) {
	int w = scene_button_width(b), e = x;
	int dim = b->look == BOX_OFF;
	if (b->key && b->key[0]) {
		e = scene_put(sc, e, y, b->key, dim ? A_DIM : 0, dim ? FG_DEFAULT
		                                                    : FG_CYAN);
		if (b->label[0])
			e++;
	}
	scene_put(sc, e, y, b->label, dim ? A_DIM : b->look == BOX_ON ? A_BOLD : 0,
	          FG_DEFAULT);
	struct box at = {x, y, w, 1};
	scene_box(sc, l, at, b->look);
	if (b->zone)
		scene_zone_add(sc, at, b->zone, b->ref);
	else
		scene_zone_add(sc, at, ZONE_KEY, ZONE_KEY_REF(b->code, b->mods));
	return x + w;
}

int scene_buttons(struct scene *sc, struct layer *l, int x, int y, int right,
                  const struct button *b, int n) {
	int cx = x;
	for (int i = 0; i < n; i++) {
		int w = scene_button_width(&b[i]);
		if (cx > x && cx + w > right) {
			cx = x;
			y += 2;
		}
		cx = scene_button(sc, l, cx, y, &b[i]) + 2;
	}
	return y;
}

int scene_toggle(struct scene *sc, struct layer *l, int x, int y, int on,
                 const char *text, int ref) {
	if (!l)
		return x;
	int rx = (x - l->col) * 100, ry = (y - l->row) * 100;
	scene_rect(sc, l, rx, ry + 15, 400, 70, 70, on ? "accent" : NULL,
	           on ? "accent" : "border", 1);
	scene_rect(sc, l, rx + (on ? 235 : 45), ry + 27, 120, 46, 50,
	           on ? "background" : "dim", NULL, 0);
	int e = scene_put(sc, x + 5, y, text, on ? 0 : A_DIM, FG_DEFAULT);
	scene_zone_add(sc, (struct box){x, y, e - x, 1}, ZONE_TOGGLE, ref);
	return e;
}

unsigned char *scene_pixels(struct scene *sc, size_t n) {
	if (n > sc->pixcap) {
		unsigned char *p = realloc(sc->pix, n);
		if (!p) {
			sc->oom = 1;
			return NULL;
		}
		sc->pix = p;
		sc->pixcap = n;
	}
	if (n)
		memset(sc->pix, 0, n);
	return sc->pix;
}

void scene_image(struct scene *sc, const struct scene_image *im) {
	for (int i = 0; i < sc->nim; i++)
		if (sc->im[i].id == im->id)
			return;
	if (sc->nim < SCENE_IMAGES)
		sc->im[sc->nim++] = *im;
}

void scene_zone_add(struct scene *sc, struct box b, enum zone_kind kind,
                    int ref) {
	if (sc->nz < SCENE_ZONES)
		sc->z[sc->nz++] =
		    (struct zone){b.x, b.y, b.x + b.w - 1, b.y + b.h - 1, kind, ref};
}

const struct zone *scene_zone(const struct scene *sc, int x, int y) {
	for (int i = sc->nz - 1; i >= 0; i--) {
		const struct zone *z = &sc->z[i];
		if (x >= z->x0 && x <= z->x1 && y >= z->y0 && y <= z->y1)
			return z;
	}
	return NULL;
}

int scene_blink(struct scene *sc, int64_t now) {
	int64_t phase = now % (2 * SCENE_BLINK_MS);
	int ms = (int)(SCENE_BLINK_MS - phase % SCENE_BLINK_MS);
	if (sc->next_ms < 0 || ms < sc->next_ms)
		sc->next_ms = ms;
	return phase < SCENE_BLINK_MS;
}

int scene_menu_layout(int w, int h, struct box *b) {
	int gx = 2, gy = 1;
	int bw = (w - 4 - gx) / 2, bh = (h - 4 - gy) / 2;
	if (bw > 56)
		bw = 56;
	if (bh > 17)
		bh = 17;
	if (bw < 14 || bh < 4)
		return -1;
	int x0 = (w - 2 * bw - gx) / 2, y0 = 1 + (h - 2 - 2 * bh - gy) / 2;
	for (int i = 0; i < BUTTONS; i++)
		b[i] = (struct box){x0 + i % 2 * (bw + gx), y0 + i / 2 * (bh + gy), bw,
		                    bh};
	return 0;
}

static int button_alerted(const struct app *a, int i) {
	return (i == SEC_NETWORK - 1 || i == SEC_PROFILES - 1) && a->m.nal > 0;
}

static int menu_summary(const struct app *a, int i, char *out, size_t size) {
	const struct model *m = &a->m;
	out[0] = '\0';
	if (i == SEC_NETWORK - 1) {
		int up = 0;
		for (int k = 0; k < m->nif; k++)
			up += !strcmp(m->ifs[k].state, "connected");
		if (!m->nif)
			return FG_DEFAULT;
		if (!up) {
			snprintf(out, size, "no connection");
			return FG_YELLOW;
		}
		snprintf(out, size, "%d connected", up);
		return FG_GREEN;
	}
	if (i == SEC_PROFILES - 1) {
		int bad = 0;
		for (int k = 0; k < m->nprof; k++)
			bad += m->profs[k].invalid;
		if (!m->nprof)
			return FG_DEFAULT;
		if (bad) {
			snprintf(out, size, "%d broken", bad);
			return FG_RED;
		}
		snprintf(out, size, "%d profiles", m->nprof);
		return FG_DEFAULT;
	}
	if (i == SEC_TOR - 1) {
		const struct m_tor *t = &m->t.tor;
		if (!t->known)
			return FG_DEFAULT;
		if (!strcmp(t->state, "starting")) {
			snprintf(out, size, "starting %d%%", t->progress);
			return FG_YELLOW;
		}
		snprintf(out, size, "%s", t->state);
		return !strcmp(t->state, "on") ? FG_GREEN : FG_DEFAULT;
	}
	if (m->w.known) {
		int in = 0, outn = 0;
		for (int k = 0; k < m->w.n; k++) {
			if (m->w.r[k].kind == RK_FIXED || m->w.r[k].kind == RK_DEFAULT)
				continue;
			if (strcmp(m->w.r[k].dir, "out"))
				in++;
			else
				outn++;
		}
		snprintf(out, size, "%d in \xc2\xb7 %d out", in, outn);
	}
	return FG_DEFAULT;
}

static void scene_menu(struct scene *sc, const struct app *a, int64_t now) {
	struct box b[BUTTONS];
	if (scene_menu_layout(sc->w, sc->h, b) < 0) {
		scene_put(sc, 1, sc->h / 2, "too small", A_DIM, FG_DEFAULT);
		return;
	}
	int lit = -1, two = 0, sfg[BUTTONS];
	char sum[BUTTONS][48];
	for (int i = 0; i < BUTTONS; i++) {
		sfg[i] = menu_summary(a, i, sum[i], sizeof(sum[i]));
		two |= b[i].h >= 7 && sum[i][0];
	}
	for (int i = 0; i < BUTTONS; i++) {
		int on = i == a->sel;
		struct layer *l = scene_layer(sc, 1 + i, 0, b[i].x, b[i].y);
		scene_rect(sc, l, 25, 25, b[i].w * 100 - 50, b[i].h * 100 - 50,
		           SCENE_RADIUS * 2, on ? "surface" : NULL,
		           on ? "focus" : "border", on ? 2 : 1);
		scene_rect(sc, l, 200, 100, b[i].w * 100 - 400,
		           b[i].h * 100 - (two ? 450 : 350), SCENE_RADIUS, NULL, "dim",
		           1);
		char key[2] = {(char)('1' + i), '\0'};
		const char *name = button_name[i];
		int lw = 2 + scene_width(name);
		int x = b[i].x + (b[i].w - lw) / 2;
		int y = b[i].y + b[i].h - (two ? 3 : 2);
		if (two)
			scene_put(sc, b[i].x + (b[i].w - scene_width(sum[i])) / 2, y + 1,
			          sum[i], sfg[i] == FG_DEFAULT ? A_DIM : 0, sfg[i]);
		x = scene_put(sc, x, y, key, A_DIM, FG_DEFAULT);
		x = scene_put(sc, x + 1, y, name, on ? A_BOLD : 0, FG_DEFAULT);
		if (button_alerted(a, i)) {
			if (lit < 0)
				lit = scene_blink(sc, now);
			if (lit)
				scene_put(sc, x + 1, y, "!", A_BOLD, FG_RED);
		}
		scene_zone_add(sc, b[i], ZONE_BUTTON, i);
	}
}

static const char *section_name(enum section s) {
	return s == SEC_MENU ? NULL : button_name[s - SEC_NETWORK];
}

int scene_build(struct scene *sc, const struct app *a, int64_t now) {
	if (sc_reset(sc, a->w, a->h) < 0)
		return -1;
	if (sc->w < 1 || sc->h < 1)
		return 0;
	const char *name = section_name(a->sec);
	int x = 1;
	if (name) {
		static const struct button back = {
		    "", " \xe2\x86\x90 ", KEY_ESC, 0, BOX_PLAIN, ZONE_NONE, 0};
		struct layer *l = scene_layer(sc, LAYER_HEAD, 0, 0, SCENE_HEAD);
		x = scene_button(sc, l, x, SCENE_HEAD, &back) + 2;
	}
	x = scene_put(sc, x, SCENE_HEAD, "icelink", A_BOLD, FG_DEFAULT);
	if (name) {
		x = scene_put(sc, x, SCENE_HEAD, " \xc2\xb7 ", A_DIM, FG_DEFAULT);
		scene_put(sc, x, SCENE_HEAD, name, A_BOLD, FG_DEFAULT);
	}
	if (!a->m.online)
		scene_right(sc, SCENE_HEAD, "tundra-networkd does not answer", 0,
		            FG_RED);
	if (a->sec == SEC_MENU) {
		scene_menu(sc, a, now);
		scene_put(sc, 1, sc->h - 1,
		          "1-4 open \xc2\xb7 hjkl Enter \xc2\xb7 Esc quit", A_DIM,
		          FG_DEFAULT);
	} else if (a->sec == SEC_NETWORK) {
		netscene_build(sc, a, now);
	} else if (a->sec == SEC_PROFILES) {
		profscene_build(sc, a);
	} else if (a->sec == SEC_TOR) {
		torscene_build(sc, a);
	} else {
		wallscene_build(sc, a);
	}
	return sc->oom ? -1 : 0;
}

int scene_row(const struct scene *sc, int y, char *out, size_t size) {
	size_t n = 0;
	if (!size || y < 0 || y >= sc->h)
		return -1;
	for (int x = 0; x < sc->w; x++) {
		const struct cell *c = &sc->cells[y * sc->w + x];
		size_t k = strlen(c->ch);
		if (n + k + 1 > size)
			return -1;
		memcpy(out + n, c->ch, k);
		n += k;
	}
	while (n && out[n - 1] == ' ')
		n--;
	out[n] = '\0';
	return (int)n;
}
