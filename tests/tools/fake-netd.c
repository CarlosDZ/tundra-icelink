#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define CLIENTS 8
#define SCRIPT (1 << 16)
#define LINE 2048

struct client {
	int fd;
	char buf[LINE];
	size_t len;
};

static char script[SCRIPT];
static FILE *logf;
static volatile sig_atomic_t stop;

static void on_term(int sig) {
	(void)sig;
	stop = 1;
}

static void answer(int fd, const char *cmd) {
	size_t n = strlen(cmd);
	for (char *p = script; *p;) {
		char *nl = strchr(p, '\n');
		char *next = nl ? nl + 1 : p + strlen(p);
		if (!strncmp(p, "> ", 2) && (size_t)(next - p) >= n + 2 &&
		    !strncmp(p + 2, cmd, n) && (p[n + 2] == '\n' || !p[n + 2])) {
			for (p = next; *p && strncmp(p, "> ", 2);) {
				nl = strchr(p, '\n');
				next = nl ? nl + 1 : p + strlen(p);
				if (write(fd, p, (size_t)(next - p)) < 0)
					return;
				p = next;
			}
			return;
		}
		p = next;
	}
	dprintf(fd, "ERROR unknown command\n");
}

static void serve(struct client *c) {
	ssize_t k = read(c->fd, c->buf + c->len, sizeof(c->buf) - 1 - c->len);
	if (k <= 0) {
		close(c->fd);
		c->fd = -1;
		c->len = 0;
		return;
	}
	c->len += (size_t)k;
	char *start = c->buf, *nl;
	while ((nl = memchr(start, '\n', c->len - (size_t)(start - c->buf)))) {
		*nl = '\0';
		fprintf(logf, "%s\n", start);
		fflush(logf);
		answer(c->fd, start);
		start = nl + 1;
	}
	c->len -= (size_t)(start - c->buf);
	memmove(c->buf, start, c->len);
}

int main(int argc, char **argv) {
	if (argc != 4) {
		fprintf(stderr, "usage: fake-netd socket script log\n");
		return 2;
	}
	FILE *in = fopen(argv[2], "r");
	size_t n = in ? fread(script, 1, sizeof(script) - 1, in) : 0;
	if (!in)
		return 1;
	fclose(in);
	script[n] = '\0';
	logf = fopen(argv[3], "w");
	if (!logf)
		return 1;
	struct sigaction sa = {.sa_handler = on_term};
	sigaction(SIGTERM, &sa, NULL);
	signal(SIGPIPE, SIG_IGN);
	struct sockaddr_un a = {.sun_family = AF_UNIX};
	snprintf(a.sun_path, sizeof(a.sun_path), "%s", argv[1]);
	unlink(argv[1]);
	int ls = socket(AF_UNIX, SOCK_STREAM, 0);
	if (ls < 0 || bind(ls, (struct sockaddr *)&a, sizeof(a)) < 0 ||
	    listen(ls, 4) < 0) {
		perror("fake-netd socket error");
		return 1;
	}
	struct client c[CLIENTS];
	for (int i = 0; i < CLIENTS; i++)
		c[i].fd = -1;
	while (!stop) {
		struct pollfd p[CLIENTS + 1] = {{ls, POLLIN, 0}};
		for (int i = 0; i < CLIENTS; i++)
			p[i + 1] = (struct pollfd){c[i].fd, POLLIN, 0};
		if (poll(p, CLIENTS + 1, -1) < 0) {
			if (errno == EINTR)
				continue;
			break;
		}
		if (p[0].revents) {
			int fd = accept(ls, NULL, NULL);
			for (int i = 0; fd >= 0 && i < CLIENTS; i++)
				if (c[i].fd < 0) {
					c[i] = (struct client){.fd = fd};
					fd = -1;
				}
			if (fd >= 0)
				close(fd);
		}
		for (int i = 0; i < CLIENTS; i++)
			if (c[i].fd >= 0 && p[i + 1].revents)
				serve(&c[i]);
	}
	unlink(argv[1]);
	return 0;
}
