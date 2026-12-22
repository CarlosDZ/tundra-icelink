#ifndef ICELINK_SUB_H
#define ICELINK_SUB_H

#include <stdio.h>

#include "launch.h"
#include "model.h"
#include "text.h"

struct run_env {
	const char *netd;
	struct launcher *launch;
	const char *share;
};

enum { ROOT_NO, ROOT_ALWAYS, ROOT_ASKED };

enum { SUB_ROOT = 3 };

struct sub {
	const char *name, *args;
	int min, max, root;
	int (*run)(const struct run_env *env, char **args, int n);
};

extern const struct sub subs[];
extern const int nsubs;

int sub_match(int argc, char *const argv[], int *used);
void sub_usage(FILE *f, const char *lead);
void sub_status_format(const struct model *m, struct buf *out);

#endif
