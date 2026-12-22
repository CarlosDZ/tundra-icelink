#ifndef ICELINK_CALL_H
#define ICELINK_CALL_H

#include "model.h"
#include "netd.h"

#define CALL_WAIT_MS 5000

struct call {
	struct netd nd;
	struct model m;
	int changed, quiet_root;
};

int call_open(struct call *c, const char *path);
int call_send(struct call *c, enum req r, const char *line);
int call_wait(struct call *c);
int call_until(struct call *c, int mask, int ms);
void call_close(struct call *c);

#endif
