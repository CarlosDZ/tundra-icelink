#ifndef ICELINK_SCENE_H
#define ICELINK_SCENE_H

#include <stddef.h>
#include <stdint.h>

#include "app.h"

#define SCENE_LAYERS 48
#define SCENE_SHAPES 512
#define SCENE_ZONES 64
#define SCENE_BLINK_MS 500

enum { A_BOLD = 1, A_DIM = 2, A_REV = 4 };

enum { FG_DEFAULT, FG_RED, FG_GREEN, FG_YELLOW, FG_BLUE, FG_MAGENTA, FG_CYAN };

struct cell {
	char ch[5];
	unsigned char attr, fg, cont;
};

enum shape_kind { SH_RECT, SH_DRAW };

struct shape {
	enum shape_kind kind;
	int x, y, w, h, radius, px;
	const char *fill, *line;
	int image, alpha;
};

#define SCENE_IMAGES 56

enum image_kind { IMG_DATA, IMG_CANVAS };

struct scene_image {
	int id, serial;
	enum image_kind kind;
	const char *b64;
	const short *len;
	size_t total;
	int nchunk, stride;
	int w, h;
	const unsigned char *pix;
	const char *colors;
};

struct layer {
	int id, above, row, col, first, n;
};

struct zone {
	int x0, y0, x1, y1;
	enum zone_kind kind;
	int ref;
};

struct scene {
	int w, h;
	struct cell *cells;
	size_t cap;
	struct layer l[SCENE_LAYERS];
	struct shape s[SCENE_SHAPES];
	struct zone z[SCENE_ZONES];
	struct scene_image im[SCENE_IMAGES];
	unsigned char *pix;
	size_t pixcap;
	int nl, ns, nz, nim, next_ms, oom;
};

struct box {
	int x, y, w, h;
};

int scene_menu_layout(int w, int h, struct box *b);
int scene_build(struct scene *sc, const struct app *a, int64_t now);
void scene_free(struct scene *sc);
const struct zone *scene_zone(const struct scene *sc, int x, int y);
int scene_row(const struct scene *sc, int y, char *out, size_t size);
int scene_put(struct scene *sc, int x, int y, const char *s, int attr, int fg);
int scene_width(const char *s);
void scene_right(struct scene *sc, int y, const char *s, int attr, int fg);
struct layer *scene_layer(struct scene *sc, int id, int above, int col,
                          int row);
void scene_rect(struct scene *sc, struct layer *l, int x, int y, int w, int h,
                int radius, const char *fill, const char *line, int px);
void scene_draw(struct scene *sc, struct layer *l, int image, int x, int y,
                int w, int h, int alpha);
void scene_image(struct scene *sc, const struct scene_image *im);
unsigned char *scene_pixels(struct scene *sc, size_t n);
void scene_zone_add(struct scene *sc, struct box b, enum zone_kind kind,
                    int ref);
int scene_blink(struct scene *sc, int64_t now);

#endif
