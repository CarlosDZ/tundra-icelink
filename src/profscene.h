#ifndef ICELINK_PROFSCENE_H
#define ICELINK_PROFSCENE_H

#include "scene.h"

#define PROFSCENE_TOP 5

#define PROFSCENE_STATE 9

enum {
	LAYER_PROF_LIST = 14,
	LAYER_PROF_BASES,
	LAYER_PROF_DETAIL,
	LAYER_PROF_ACTS,
	LAYER_PROF_FORM,
	LAYER_PROF_HELP,
	LAYER_PROF_BASE,
	LAYER_PROF_CUR,
	LAYER_PROF_EDIT,
	LAYER_PROF_BUTTONS,
	LAYER_PROF_FIELD,
	LAYER_PROF_BOX
};

void profscene_value(const struct app *a, const char *key, const char *value,
                     char *out, size_t size);
void profscene_build(struct scene *sc, const struct app *a);
int profscene_offset(int cur, int count, int avail);
void profscene_cursor(struct scene *sc, int y, int x, int w);
void profscene_box(struct scene *sc, struct box b);
struct box profscene_place(const struct scene *sc, int x, int y, int w, int h,
                           int top, int bottom);
void profscene_list_box(struct scene *sc, char (*opts)[MODEL_VALUE],
                        char (*notes)[MODEL_VALUE], int n, int choice, int x,
                        int y, int top, int bottom, int ref0, int minw);
int profscene_split(const char *name, char *num, size_t nsize, char *text,
                    size_t tsize);

#endif
