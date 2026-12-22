#include "call.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static void call_line(void *data, const char *line) {
	struct call *c = data;
	c->changed |= model_line(&c->m, line);
}

int call_open(struct call *c, const char *path) {
	netd_init(&c->nd, path);
	model_init(&c->m);
	c->changed = c->quiet_root = 0;
	if (netd_connect(&c->nd, 0) < 0) {
		fprintf(stderr, "icelink: tundra-networkd does not answer\n");
		return -1;
	}
	c->m.online = 1;
	return 0;
}

int call_send(struct call *c, enum req r, const char *line) {
	if (netd_send(&c->nd, line) < 0) {
		fprintf(stderr, "icelink: tundra-networkd closed the connection\n");
		return -1;
	}
	model_sent(&c->m, r);
	return 0;
}

static int64_t call_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static int call_read(struct call *c, int ms) {
	struct pollfd p = {c->nd.fd, POLLIN, 0};
	int r = poll(&p, 1, ms);
	if (r < 0 && errno == EINTR)
		return -1;
	if (r == 0) {
		fprintf(stderr, "icelink: tundra-networkd does not answer\n");
		return -1;
	}
	if (r < 0 || netd_read(&c->nd, call_line, c) < 0) {
		fprintf(stderr, "icelink: tundra-networkd closed the connection\n");
		return -1;
	}
	return 0;
}

int call_wait(struct call *c) {
	c->m.error[0] = '\0';
	while (c->m.npending)
		if (call_read(c, CALL_WAIT_MS) < 0)
			return -1;
	if (c->m.error[0]) {
		if (!c->quiet_root || strcmp(c->m.error, "root required"))
			fprintf(stderr, "icelink: %s\n", c->m.error);
		return -1;
	}
	return 0;
}

int call_until(struct call *c, int mask, int ms) {
	int64_t end = call_ms() + ms;
	while (!(c->changed & mask)) {
		int left = (int)(end - call_ms());
		if (left <= 0) {
			fprintf(stderr, "icelink: tundra-networkd does not answer\n");
			return -1;
		}
		if (call_read(c, left) < 0)
			return -1;
	}
	return 0;
}

void call_close(struct call *c) { netd_close(&c->nd); }
