#ifndef ICELINK_NETD_H
#define ICELINK_NETD_H

#include <stddef.h>
#include <stdint.h>

#define NETD_PATH "/run/tundra/network.socket"
#define NETD_BUF 8192
#define NETD_RETRY_MS 5000

struct netd {
	const char *path;
	int fd;
	char buf[NETD_BUF];
	size_t len;
	int64_t retry_at;
};

void netd_init(struct netd *n, const char *path);
int netd_connect(struct netd *n, int64_t now);
int netd_send(struct netd *n, const char *line);
int netd_read(struct netd *n, void (*line)(void *data, const char *line),
              void *data);
void netd_close(struct netd *n);

#endif
