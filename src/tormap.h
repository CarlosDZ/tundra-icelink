#ifndef ICELINK_TORMAP_H
#define ICELINK_TORMAP_H

#include <stddef.h>
#include <stdint.h>

#include "text.h"
#include "tormodel.h"

#define TORMAP_COUNTRIES 320
#define TORMAP_MAX 2048
#define TORMAP_FILE (1 << 20)
#define TORMAP_SIZES 3

struct tormap_cc {
	char cc[4];
	short x, y;
};

struct tormap {
	int w, h;
	struct buf b64;
	struct tormap_cc cc[TORMAP_COUNTRIES];
	int ncc;
};

int tormap_size(const unsigned char *toa, size_t n, int *w, int *h);
int tormap_countries(struct tormap *m, const char *text);
int tormap_point(const struct tormap *m, const char *cc, int *x, int *y);
void tormap_scale(struct tormap *m, const struct tormap *base);
int tormap_rows(const struct tormap *m);
void tormap_dot(unsigned char *pix, int w, int h, int x, int y, int r,
                unsigned char v);
void tormap_line(unsigned char *pix, int w, int h, int x0, int y0, int x1,
                 int y1, unsigned char v);
uint32_t tormap_paint(const struct tormap *m, const struct m_circ *c,
                      unsigned char *pix);

#endif
