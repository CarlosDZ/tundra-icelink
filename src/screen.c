#include "screen.h"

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
		snprintf(n, sizeof(n), ";%d", 30 + fg);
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
	}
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
	int ids[SCENE_LAYERS];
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
		if (old < 0 || strcmp(s->layer[old], layer[i]))
			buf_adds(out, layer[i]);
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
