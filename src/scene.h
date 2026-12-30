#ifndef ICELINK_SCENE_H
#define ICELINK_SCENE_H

#include <stddef.h>
#include <stdint.h>

#include "app.h"

#define SCENE_LAYERS 48
#define SCENE_SHAPES 512
#define SCENE_ZONES 192
#define SCENE_BLINK_MS 500

enum { A_BOLD = 1, A_DIM = 2, A_REV = 4 };

enum {
	FG_DEFAULT,
	FG_RED,
	FG_GREEN,
	FG_YELLOW,
	FG_BLUE,
	FG_MAGENTA,
	FG_CYAN,
	FG_SKY = 12,
	FG_INK = 16
};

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

#define SCENE_HEAD 1
#define SCENE_SUB 3
#define SCENE_MX 50
#define SCENE_CUT 6
#define SCENE_MY 35
#define SCENE_RADIUS 25
#define SCENE_CHIPS 48
#define SCENE_WIDE 120

enum { LAYER_HEAD = 5, LAYER_TABS };

enum box_look { BOX_PLAIN, BOX_FOCUS, BOX_ON, BOX_OFF, BOX_PICK };

struct button {
	const char *key, *label;
	uint32_t code;
	unsigned mods;
	enum box_look look;
	enum zone_kind zone;
	int ref;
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
struct chip {
	const char *num, *text, *fill;
	int fg, chosen_fg;
};

struct pen {
	struct scene *sc;
	struct layer *l;
	int x, y, right, full;
};

int scene_pen_fits(struct pen *p, int w);
void scene_pen_text(struct pen *p, const char *s, int attr, int fg);
void scene_pen_chip(struct pen *p, const char *num, const char *s,
                    const char *fill, const char *line, int attr, int fg);
struct layer *scene_panel(struct scene *sc, int id, struct box b, int focus);
int scene_tabs(struct scene *sc, struct layer *l, int x, int y,
               const char *const *tabs, int n, int cur, int zones);
void scene_bar(struct scene *sc, struct layer *l, struct box b, int focus);
int scene_chips(struct scene *sc, struct layer *l, int x, int y, int right,
                const struct chip *c, int n, int cur, int ref0);
void scene_pill(struct scene *sc, struct layer *l, struct box b,
                const char *fill, const char *line, int px);
void scene_box(struct scene *sc, struct layer *l, struct box b,
               enum box_look look);
int scene_button_width(const struct button *b);
int scene_button(struct scene *sc, struct layer *l, int x, int y,
                 const struct button *b);
int scene_buttons(struct scene *sc, struct layer *l, int x, int y, int right,
                  const struct button *b, int n);
int scene_toggle(struct scene *sc, struct layer *l, int x, int y, int on,
                 const char *text, int ref);
void scene_image(struct scene *sc, const struct scene_image *im);
unsigned char *scene_pixels(struct scene *sc, size_t n);
void scene_zone_add(struct scene *sc, struct box b, enum zone_kind kind,
                    int ref);
int scene_blink(struct scene *sc, int64_t now);

#endif
