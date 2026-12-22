#include "launch.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include "spawn.h"
#include "sub.h"

static const char *const ip_allowed[][4] = {
    {"link", "show", NULL},  {"link", "show", "--verbose", NULL},
    {"addr", "show", NULL},  {"addr", "show", "--verbose", NULL},
    {"route", "show", NULL}, {"route", "show", "--verbose", NULL},
};

static int ip_valid(int argc, char *const argv[]) {
	for (size_t i = 0; i < sizeof(ip_allowed) / sizeof(ip_allowed[0]); i++) {
		int n = 0;
		while (n < 4 && ip_allowed[i][n])
			n++;
		int same = n == argc;
		for (int k = 0; same && k < n; k++)
			same = !strcmp(ip_allowed[i][k], argv[k]);
		if (same)
			return 1;
	}
	return 0;
}

static int arg_valid(const char *s) {
	size_t n = strlen(s);
	if (!n || n > LAUNCH_ARG)
		return 0;
	for (size_t i = 0; i < n; i++)
		if ((unsigned char)s[i] < 0x20 || s[i] == 0x7f)
			return 0;
	return 1;
}

int launch_valid(enum launch_kind kind, int argc, char *const argv[]) {
	if (argc < 1 || argc > LAUNCH_ARGS)
		return 0;
	for (int i = 0; i < argc; i++)
		if (!arg_valid(argv[i]))
			return 0;
	if (kind == LAUNCH_IP)
		return ip_valid(argc, argv);
	if (kind != LAUNCH_SUDO)
		return 0;
	int used, s = sub_match(argc, argv, &used);
	return s >= 0 && subs[s].root && argc - used >= subs[s].min &&
	       argc - used <= subs[s].max;
}

int launch_argv(const struct launch_paths *p, enum launch_kind kind, int flags,
                int argc, char *const argv[], char **out) {
	int n = 0;
	if (kind == LAUNCH_SUDO) {
		out[n++] = (char *)p->sudo;
		if (flags & LAUNCH_ASKPASS)
			out[n++] = "-A";
		out[n++] = "--";
		out[n++] = (char *)p->icelink;
	} else {
		out[n++] = (char *)p->ip;
	}
	for (int i = 0; i < argc; i++)
		out[n++] = argv[i];
	out[n] = NULL;
	return n;
}

static void launch_reply(int fd, int status, const char *out, size_t len) {
	char msg[sizeof(int) + LAUNCH_OUT];
	int32_t st = status;
	if (len > LAUNCH_OUT)
		len = LAUNCH_OUT;
	memcpy(msg, &st, sizeof(st));
	if (len)
		memcpy(msg + sizeof(st), out, len);
	send(fd, msg, sizeof(st) + len, MSG_NOSIGNAL);
}

static int launch_split(char *msg, size_t n, char **argv) {
	int argc = 0;
	if (!n || msg[n - 1] != '\0')
		return -1;
	for (size_t i = 0; i < n; i += strlen(msg + i) + 1) {
		if (argc == LAUNCH_ARGS)
			return -1;
		argv[argc++] = msg + i;
	}
	return argc;
}

static void launch_serve(int fd, const struct launch_paths *p) {
	static char msg[LAUNCH_MSG];
	for (;;) {
		ssize_t n = recv(fd, msg, sizeof(msg), 0);
		if (n < 0 && errno == EINTR)
			continue;
		if (n < 2)
			_exit(0);
		char *args[LAUNCH_ARGS], *argv[LAUNCH_ARGS + 5];
		enum launch_kind kind = (enum launch_kind)msg[0];
		int flags = msg[1];
		int argc = launch_split(msg + 2, (size_t)n - 2, args);
		if (argc < 0 || !launch_valid(kind, argc, args)) {
			static const char no[] = "icelink: refused to run that\n";
			launch_reply(fd, -1, no, sizeof(no) - 1);
			continue;
		}
		launch_argv(p, kind, flags, argc, args, argv);
		int status = -1;
		if (!(flags & LAUNCH_CAPTURE)) {
			spawn_wait(argv, &status);
			launch_reply(fd, status, NULL, 0);
			continue;
		}
		char *out = NULL;
		size_t len = 0;
		spawn_capture(argv, &out, &len, &status);
		launch_reply(fd, status, out, len);
		free(out);
	}
}

static int launch_drop(void) {
	gid_t g = getgid(), r, e, s;
	if (setresgid(g, g, g) < 0 || getresgid(&r, &e, &s) < 0 || r != g ||
	    e != g || s != g)
		return -1;
	return 0;
}

int launch_start(struct launcher *l, const struct launch_paths *p) {
	int sv[2];
	l->pid = -1;
	l->fd = -1;
	if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) < 0) {
		perror("socketpair error");
		return -1;
	}
	pid_t parent = getpid(), pid = fork();
	if (pid < 0) {
		perror("fork error");
		close(sv[0]);
		close(sv[1]);
		return -1;
	}
	if (pid == 0) {
		close(sv[0]);
		if (launch_drop() < 0)
			_exit(1);
		if (prctl(PR_SET_PDEATHSIG, SIGTERM) < 0 || getppid() != parent)
			_exit(0);
		if (sv[1] != 3 ? dup3(sv[1], 3, O_CLOEXEC) < 0
		               : fcntl(3, F_SETFD, FD_CLOEXEC) < 0)
			_exit(1);
		close_range(4, ~0U, 0);
		signal(SIGPIPE, SIG_IGN);
		launch_serve(3, p);
	}
	close(sv[1]);
	l->pid = pid;
	l->fd = sv[0];
	return 0;
}

int launch_send(struct launcher *l, enum launch_kind kind, int flags, int argc,
                char *const argv[]) {
	static char msg[LAUNCH_MSG];
	size_t n = 2;
	if (l->fd < 0)
		return -1;
	msg[0] = (char)kind;
	msg[1] = (char)flags;
	for (int i = 0; i < argc; i++) {
		size_t k = strlen(argv[i]) + 1;
		if (n + k > sizeof(msg))
			return -1;
		memcpy(msg + n, argv[i], k);
		n += k;
	}
	int r = send(l->fd, msg, n, MSG_NOSIGNAL) < 0 ? -1 : 0;
	explicit_bzero(msg, n);
	return r;
}

int launch_recv(struct launcher *l, char *out, size_t size, int *status) {
	static char reply[sizeof(int32_t) + LAUNCH_OUT];
	*status = -1;
	if (size)
		out[0] = '\0';
	ssize_t r;
	do
		r = recv(l->fd, reply, sizeof(reply), 0);
	while (r < 0 && errno == EINTR);
	if (r < (ssize_t)sizeof(int32_t))
		return -1;
	int32_t st;
	memcpy(&st, reply, sizeof(st));
	*status = st;
	size_t len = (size_t)r - sizeof(st);
	if (size) {
		if (len >= size)
			len = size - 1;
		memcpy(out, reply + sizeof(st), len);
		out[len] = '\0';
	}
	return st < 0 ? -1 : 0;
}

int launch_run(struct launcher *l, enum launch_kind kind, int flags, int argc,
               char *const argv[], char *out, size_t size, int *status) {
	*status = -1;
	if (size)
		out[0] = '\0';
	if (launch_send(l, kind, flags, argc, argv) < 0)
		return -1;
	return launch_recv(l, out, size, status);
}

void launch_stop(struct launcher *l) {
	if (l->fd >= 0)
		close(l->fd);
	if (l->pid > 0)
		while (waitpid(l->pid, NULL, 0) < 0 && errno == EINTR)
			;
	l->fd = -1;
	l->pid = -1;
}
