#include "tormap.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

int tormap_size(const unsigned char *toa, size_t n, int *w, int *h) {
	if (n < 24 || memcmp(toa, "TOA", 3))
		return -1;
	*w = toa[6] | toa[7] << 8;
	*h = toa[8] | toa[9] << 8;
	if (*w < 1 || *h < 1 || *w > TORMAP_MAX || *h > TORMAP_MAX)
		return -1;
	return 0;
}

static int tm_number(const char **p, long max, long *out) {
	char *end;
	long v = strtol(*p, &end, 10);
	if (end == *p || v < 0 || v >= max)
		return -1;
	*p = end;
	*out = v;
	return 0;
}

int tormap_countries(struct tormap *m, const char *text) {
	m->ncc = 0;
	for (const char *p = text; *p && m->ncc < TORMAP_COUNTRIES;) {
		const char *end = strchr(p, '\n');
		size_t len = end ? (size_t)(end - p) : strlen(p);
		char line[64];
		long x, y;
		if (len < sizeof(line)) {
			memcpy(line, p, len);
			line[len] = '\0';
			const char *q = line + 2;
			struct tormap_cc *c = &m->cc[m->ncc];
			if (len > 2 && line[0] >= 'a' && line[0] <= 'z' && line[1] >= 'a' &&
			    line[1] <= 'z' && *q == ' ' && tm_number(&q, m->w, &x) == 0 &&
			    tm_number(&q, m->h, &y) == 0 && !*q) {
				memcpy(c->cc, line, 2);
				c->cc[2] = '\0';
				c->x = (short)x;
				c->y = (short)y;
				m->ncc++;
			}
		}
		p += len + (end != NULL);
	}
	return m->ncc;
}

int tormap_point(const struct tormap *m, const char *cc, int *x, int *y) {
	for (int i = 0; i < m->ncc; i++)
		if (!strcasecmp(m->cc[i].cc, cc)) {
			*x = m->cc[i].x;
			*y = m->cc[i].y;
			return 0;
		}
	return -1;
}

void tormap_scale(struct tormap *m, const struct tormap *base) {
	m->ncc = 0;
	for (int i = 0; i < base->ncc; i++) {
		struct tormap_cc *c = &m->cc[m->ncc++];
		*c = base->cc[i];
		c->x = (short)(base->cc[i].x * m->w / base->w);
		c->y = (short)(base->cc[i].y * m->h / base->h);
	}
}

int tormap_rows(const struct tormap *m) { return m->h * 3 / 20; }

static void tm_set(unsigned char *pix, int w, int h, int x, int y,
                   unsigned char v) {
	if (x >= 0 && y >= 0 && x < w && y < h && pix[y * w + x] < v)
		pix[y * w + x] = v;
}

void tormap_dot(unsigned char *pix, int w, int h, int x, int y, int r,
                unsigned char v) {
	for (int dy = -r; dy <= r; dy++)
		for (int dx = -r; dx <= r; dx++)
			if (dx * dx + dy * dy <= r * r + r)
				tm_set(pix, w, h, x + dx, y + dy, v);
}

void tormap_line(unsigned char *pix, int w, int h, int x0, int y0, int x1,
                 int y1, unsigned char v) {
	int dx = abs(x1 - x0), dy = -abs(y1 - y0);
	int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
	for (;;) {
		tm_set(pix, w, h, x0, y0, v);
		if (x0 == x1 && y0 == y1)
			return;
		int e2 = 2 * err;
		if (e2 >= dy) {
			err += dy;
			x0 += sx;
		}
		if (e2 <= dx) {
			err += dx;
			y0 += sy;
		}
	}
}

static uint32_t tm_hash(uint32_t h, int v) {
	for (int i = 0; i < 4; i++) {
		h ^= (uint32_t)(v >> (8 * i)) & 0xff;
		h *= 16777619u;
	}
	return h;
}

uint32_t tormap_paint(const struct tormap *m, const struct m_circ *c,
                      unsigned char *pix) {
	uint32_t hash = tm_hash(tm_hash(2166136261u, m->w), m->h);
	int px[TOR_HOPS], py[TOR_HOPS], n = 0;
	for (int i = 0; i < c->nhop && i < TOR_HOPS; i++)
		if (tormap_point(m, c->hop[i].cc, &px[n], &py[n]) == 0) {
			hash = tm_hash(tm_hash(hash, px[n]), py[n]);
			n++;
		}
	for (int i = 1; i < n; i++)
		tormap_line(pix, m->w, m->h, px[i - 1], py[i - 1], px[i], py[i], 1);
	for (int i = 0; i < n; i++)
		tormap_dot(pix, m->w, m->h, px[i], py[i], 1, 2);
	return hash;
}
