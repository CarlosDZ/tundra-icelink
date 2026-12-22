#include "scene.h"

#include <stdlib.h>
#include <string.h>

#include "netscene.h"
#include "profscene.h"
#include "text.h"
#include "torscene.h"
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
	if (!l || sc->ns == SCENE_SHAPES)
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
	if (bw > 28)
		bw = 28;
	if (bh > 11)
		bh = 11;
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

static void scene_menu(struct scene *sc, const struct app *a, int64_t now) {
	struct box b[BUTTONS];
	if (scene_menu_layout(sc->w, sc->h, b) < 0) {
		scene_put(sc, 1, sc->h / 2, "too small", A_DIM, FG_DEFAULT);
		return;
	}
	int lit = -1;
	for (int i = 0; i < BUTTONS; i++) {
		int on = i == a->sel;
		struct layer *l = scene_layer(sc, 1 + i, 0, b[i].x, b[i].y);
		scene_rect(sc, l, 25, 25, b[i].w * 100 - 50, b[i].h * 100 - 50, 60,
		           on ? "surface" : NULL, on ? "focus" : "border", on ? 2 : 1);
		scene_rect(sc, l, 150, 75, b[i].w * 100 - 300, b[i].h * 100 - 250, 30,
		           NULL, "dim", 1);
		char key[2] = {(char)('1' + i), '\0'};
		const char *name = button_name[i];
		int lw = 2 + scene_width(name);
		int x = b[i].x + (b[i].w - lw) / 2, y = b[i].y + b[i].h - 2;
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
	int x = scene_put(sc, 1, 0, "icelink", A_BOLD, FG_DEFAULT);
	const char *name = section_name(a->sec);
	if (name) {
		x = scene_put(sc, x, 0, " \xc2\xb7 ", A_DIM, FG_DEFAULT);
		scene_put(sc, x, 0, name, A_BOLD, FG_DEFAULT);
	}
	if (!a->m.online)
		scene_right(sc, 0, "tundra-networkd does not answer", 0, FG_RED);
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
		scene_put(sc, 1, sc->h - 1, "Esc menu", A_DIM, FG_DEFAULT);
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
