#include "screen.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void screen_forget(struct screen *s) {
	for (int y = 0; s->rows && y < s->h; y++)
		free(s->rows[y]);
	free(s->rows);
	for (int i = 0; i < s->nl; i++)
		free(s->layer[i]);
	memset(s, 0, sizeof(*s));
}

static void sgr(struct buf *b, int attr, int fg) {
	buf_adds(b, "\x1b[0");
	if (attr & A_BOLD)
		buf_adds(b, ";1");
	if (attr & A_DIM)
		buf_adds(b, ";2");
	if (attr & A_REV)
		buf_adds(b, ";7");
	if (fg != FG_DEFAULT) {
		char n[8];
		snprintf(n, sizeof(n), ";%d",
		         fg == FG_INK ? 30 : fg < 8 ? 30 + fg : 90 + fg - 8);
		buf_adds(b, n);
	}
	buf_addc(b, 'm');
}

static char *row_of(const struct scene *sc, int y) {
	struct buf b = {0};
	int attr = -1, fg = -1;
	for (int x = 0; x < sc->w; x++) {
		const struct cell *c = &sc->cells[y * sc->w + x];
		if (c->cont)
			continue;
		if (c->attr != attr || c->fg != fg) {
			attr = c->attr;
			fg = c->fg;
			sgr(&b, attr, fg);
		}
		buf_adds(&b, c->ch);
	}
	buf_adds(&b, "\x1b[0m");
	return buf_take(&b);
}

static void num(struct buf *b, int v) {
	char n[24];
	int a = v < 0 ? -v : v;
	snprintf(n, sizeof(n), " %s%d.%02d", v < 0 ? "-" : "", a / 100, a % 100);
	buf_adds(b, n);
}

void screen_layer(const struct scene *sc, const struct layer *l,
                  struct buf *b) {
	char head[48];
	snprintf(head, sizeof(head), "frost layer %d %s", l->id,
	         l->above ? "above" : "below");
	buf_adds(b, head);
	for (int i = l->first; i < l->first + l->n; i++) {
		const struct shape *s = &sc->s[i];
		if (s->kind == SH_DRAW) {
			char id[24];
			snprintf(id, sizeof(id), "; draw %d", s->image);
			buf_adds(b, id);
			num(b, s->x);
			num(b, s->y);
			num(b, s->w);
			num(b, s->h);
			if (s->alpha) {
				snprintf(id, sizeof(id), " alpha %d", s->alpha);
				buf_adds(b, id);
			}
			continue;
		}
		buf_adds(b, "; rect");
		num(b, s->x);
		num(b, s->y);
		num(b, s->w);
		num(b, s->h);
		if (s->radius) {
			buf_adds(b, " radius");
			num(b, s->radius);
		}
		if (s->fill) {
			buf_adds(b, " fill ");
			buf_adds(b, s->fill);
		}
		if (s->line) {
			char px[16];
			snprintf(px, sizeof(px), " %d", s->px);
			buf_adds(b, " line ");
			buf_adds(b, s->line);
			buf_adds(b, px);
		}
		buf_adds(b, " edge pixel");
	}
}

struct lbox {
	int x0, y0, x1, y1;
};

static struct lbox lbox(const struct scene *sc, const struct layer *l) {
	struct lbox b = {INT_MAX, INT_MAX, INT_MIN, INT_MIN};
	for (int i = l->first; i < l->first + l->n; i++) {
		const struct shape *s = &sc->s[i];
		int x = l->col * 100 + s->x, y = l->row * 100 + s->y;
		b.x0 = x < b.x0 ? x : b.x0;
		b.y0 = y < b.y0 ? y : b.y0;
		b.x1 = x + s->w > b.x1 ? x + s->w : b.x1;
		b.y1 = y + s->h > b.y1 ? y + s->h : b.y1;
	}
	return b;
}

static int lover(const struct lbox *a, const struct lbox *b) {
	return a->x0 < b->x1 && b->x0 < a->x1 && a->y0 < b->y1 && b->y0 < a->y1;
}

static int bbox(const struct scene_image *im, int *x0, int *y0, int *x1,
                int *y1) {
	*x0 = im->w;
	*y0 = im->h;
	*x1 = *y1 = -1;
	for (int y = 0; y < im->h; y++)
		for (int x = 0; x < im->w; x++)
			if (im->pix[(size_t)y * (size_t)im->w + (size_t)x]) {
				*x0 = x < *x0 ? x : *x0;
				*x1 = x > *x1 ? x : *x1;
				*y0 = y < *y0 ? y : *y0;
				*y1 = y;
			}
	return *x1 >= 0;
}

static void upload_data(struct buf *out, const struct scene_image *im) {
	char head[96];
	for (int k = 0; k < im->nchunk; k++) {
		size_t at = (size_t)k * (size_t)im->stride;
		size_t n = im->len                               ? (size_t)im->len[k]
		           : im->total - at < (size_t)im->stride ? im->total - at
		                                                 : (size_t)im->stride;
		snprintf(head, sizeof(head), "\x1b_frost image %d %s ", im->id,
		         k == im->nchunk - 1 ? "data" : "part");
		buf_adds(out, head);
		buf_add(out, im->b64 + at, n);
		buf_adds(out, "\x1b\\");
	}
}

static void upload(struct buf *out, const struct scene_image *im) {
	char head[96];
	int x0, y0, x1, y1;
	if (im->kind == IMG_DATA) {
		upload_data(out, im);
		return;
	}
	snprintf(head, sizeof(head), "\x1b_frost image %d canvas %d %d\x1b\\",
	         im->id, im->w, im->h);
	buf_adds(out, head);
	if (im->colors) {
		snprintf(head, sizeof(head), "\x1b_frost image %d colors 1 ", im->id);
		buf_adds(out, head);
		buf_adds(out, im->colors);
		buf_adds(out, "\x1b\\");
	}
	if (!im->pix || !bbox(im, &x0, &y0, &x1, &y1))
		return;
	int bw = x1 - x0 + 1, band = 65536 / bw;
	for (int y = y0; y <= y1; y += band) {
		int rows = y1 + 1 - y < band ? y1 + 1 - y : band;
		snprintf(head, sizeof(head), "\x1b_frost image %d zone %d %d %d %d ",
		         im->id, x0, y, bw, rows);
		buf_adds(out, head);
		struct b64s e = {out, 0, 0};
		for (int r = y; r < y + rows; r++)
			for (int x = x0; x <= x1; x++)
				b64_byte(&e, im->pix[(size_t)r * (size_t)im->w + (size_t)x]);
		b64_end(&e);
		buf_adds(out, "\x1b\\");
	}
}

static void images(struct screen *s, const struct scene *sc, struct buf *out) {
	int id[SCENE_IMAGES], serial[SCENE_IMAGES];
	for (int i = 0; i < sc->nim; i++) {
		const struct scene_image *im = &sc->im[i];
		int k = 0;
		while (k < s->nimg && s->img_id[k] != im->id)
			k++;
		if (k == s->nimg || s->img_serial[k] != im->serial)
			upload(out, im);
		id[i] = im->id;
		serial[i] = im->serial;
	}
	for (int k = 0; k < s->nimg; k++) {
		int kept = 0;
		for (int i = 0; i < sc->nim; i++)
			kept |= id[i] == s->img_id[k];
		if (!kept) {
			char drop[48];
			snprintf(drop, sizeof(drop), "\x1b_frost image %d drop\x1b\\",
			         s->img_id[k]);
			buf_adds(out, drop);
		}
	}
	memcpy(s->img_id, id, (size_t)sc->nim * sizeof(*id));
	memcpy(s->img_serial, serial, (size_t)sc->nim * sizeof(*serial));
	s->nimg = sc->nim;
}

static char *layer_of(const struct scene *sc, const struct layer *l) {
	struct buf b = {0};
	char at[32];
	snprintf(at, sizeof(at), "\x1b[%d;%dH\x1b_", l->row + 1, l->col + 1);
	buf_adds(&b, at);
	screen_layer(sc, l, &b);
	buf_adds(&b, "\x1b\\");
	return buf_take(&b);
}

static int find(const int *ids, int n, int id) {
	for (int i = 0; i < n; i++)
		if (ids[i] == id)
			return i;
	return -1;
}

int screen_encode(struct screen *s, const struct scene *sc, struct buf *out) {
	int full = !s->rows || s->w != sc->w || s->h != sc->h;
	if (full) {
		screen_forget(s);
		buf_adds(out, "\x1b[0m\x1b[2J");
		s->rows = calloc((size_t)(sc->h > 0 ? sc->h : 1), sizeof(*s->rows));
		if (!s->rows)
			return -1;
		s->w = sc->w;
		s->h = sc->h;
	}
	for (int y = 0; y < sc->h; y++) {
		char *r = row_of(sc, y);
		if (!r)
			return -1;
		if (s->rows[y] && !strcmp(s->rows[y], r)) {
			free(r);
			continue;
		}
		char at[24];
		snprintf(at, sizeof(at), "\x1b[%d;1H", y + 1);
		buf_adds(out, at);
		buf_adds(out, r);
		free(s->rows[y]);
		s->rows[y] = r;
	}
	images(s, sc, out);
	int ids[SCENE_LAYERS], last = -1, nsent = 0;
	struct lbox sent[SCENE_LAYERS];
	char *layer[SCENE_LAYERS];
	for (int i = 0; i < sc->nl; i++) {
		ids[i] = sc->l[i].id;
		layer[i] = layer_of(sc, &sc->l[i]);
		if (!layer[i]) {
			for (int k = 0; k < i; k++)
				free(layer[k]);
			return -1;
		}
		int old = find(s->ids, s->nl, ids[i]);
		struct lbox box = lbox(sc, &sc->l[i]);
		int send = old < 0 || old < last || strcmp(s->layer[old], layer[i]);
		for (int k = 0; !send && k < nsent; k++)
			send = lover(&box, &sent[k]);
		if (send) {
			buf_adds(out, layer[i]);
			sent[nsent++] = box;
		}
		if (old >= 0)
			last = old;
	}
	for (int i = 0; i < s->nl; i++) {
		if (find(ids, sc->nl, s->ids[i]) < 0) {
			char del[48];
			snprintf(del, sizeof(del), "\x1b_frost delete %d\x1b\\", s->ids[i]);
			buf_adds(out, del);
		}
		free(s->layer[i]);
	}
	memcpy(s->ids, ids, (size_t)sc->nl * sizeof(*ids));
	memcpy(s->layer, layer, (size_t)sc->nl * sizeof(*layer));
	s->nl = sc->nl;
	return out->oom ? -1 : 0;
}
