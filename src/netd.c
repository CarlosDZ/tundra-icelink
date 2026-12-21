#include "netd.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "term.h"

void netd_init(struct netd *n, const char *path) {
	memset(n, 0, sizeof(*n));
	n->path = path;
	n->fd = -1;
}

void netd_close(struct netd *n) {
	if (n->fd >= 0)
		close(n->fd);
	n->fd = -1;
	n->len = 0;
}

int netd_connect(struct netd *n, int64_t now) {
	struct sockaddr_un a = {.sun_family = AF_UNIX};
	if (n->fd >= 0)
		return 0;
	if (now < n->retry_at)
		return -1;
	n->retry_at = now + NETD_RETRY_MS;
	if (strlen(n->path) >= sizeof(a.sun_path))
		return -1;
	snprintf(a.sun_path, sizeof(a.sun_path), "%s", n->path);
	n->fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (n->fd < 0)
		return -1;
	if (connect(n->fd, (struct sockaddr *)&a, sizeof(a)) < 0) {
		netd_close(n);
		return -1;
	}
	struct timeval tv = {NETD_RETRY_MS / 1000, 0};
	setsockopt(n->fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
	return 1;
}

int netd_send(struct netd *n, const char *line) {
	if (n->fd < 0)
		return -1;
	size_t len = strlen(line);
	if (memchr(line, '\n', len) || term_put(n->fd, line, len) < 0 ||
	    term_put(n->fd, "\n", 1) < 0) {
		netd_close(n);
		return -1;
	}
	return 0;
}

int netd_read(struct netd *n, void (*line)(void *data, const char *line),
              void *data) {
	ssize_t k;
	do
		k = read(n->fd, n->buf + n->len, sizeof(n->buf) - 1 - n->len);
	while (k < 0 && errno == EINTR);
	if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
		return 0;
	if (k <= 0) {
		netd_close(n);
		return -1;
	}
	n->len += (size_t)k;
	char *start = n->buf, *nl;
	while ((nl = memchr(start, '\n', n->len - (size_t)(start - n->buf)))) {
		*nl = '\0';
		line(data, start);
		start = nl + 1;
	}
	n->len -= (size_t)(start - n->buf);
	memmove(n->buf, start, n->len);
	if (n->len == sizeof(n->buf) - 1)
		n->len = 0;
	return 1;
}
