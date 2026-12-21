#include "spawn.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

int spawn_drop(void) {
	gid_t g = getgid();
	if (setgid(g) < 0 || getegid() != g)
		return -1;
	return 0;
}

static void spawn_child(char *const argv[], int out) {
	int null = open("/dev/null", O_RDONLY | O_CLOEXEC);
	if (spawn_drop() < 0 || null < 0 || dup2(null, STDIN_FILENO) < 0 ||
	    dup2(out, STDOUT_FILENO) < 0 || dup2(out, STDERR_FILENO) < 0)
		_exit(127);
	signal(SIGPIPE, SIG_DFL);
	execv(argv[0], argv);
	dprintf(STDERR_FILENO, "%s: %s\n", argv[0], strerror(errno));
	_exit(127);
}

static int64_t spawn_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

int spawn_capture(char *const argv[], char **out, size_t *len, int *status) {
	int p[2];
	*out = NULL;
	*len = 0;
	if (pipe2(p, O_CLOEXEC) < 0) {
		perror("pipe2 error");
		return -1;
	}
	pid_t pid = fork();
	if (pid < 0) {
		perror("fork error");
		close(p[0]);
		close(p[1]);
		return -1;
	}
	if (pid == 0)
		spawn_child(argv, p[1]);
	close(p[1]);
	char *buf = malloc(SPAWN_OUT_MAX + 1);
	size_t n = 0;
	int64_t until = spawn_ms() + SPAWN_TIMEOUT_MS;
	for (;;) {
		struct pollfd pf = {p[0], POLLIN, 0};
		int left = (int)(until - spawn_ms());
		int r = left > 0 ? poll(&pf, 1, left) : 0;
		if (r < 0 && errno == EINTR)
			continue;
		if (r <= 0) {
			kill(pid, SIGKILL);
			break;
		}
		char tmp[4096];
		ssize_t k = read(p[0], tmp, sizeof(tmp));
		if (k < 0 && errno == EINTR)
			continue;
		if (k <= 0)
			break;
		size_t take = (size_t)k;
		if (buf && n + take > SPAWN_OUT_MAX)
			take = SPAWN_OUT_MAX - n;
		if (buf)
			memcpy(buf + n, tmp, take);
		n += take;
	}
	close(p[0]);
	int st = 0;
	while (waitpid(pid, &st, 0) < 0 && errno == EINTR)
		;
	if (!buf)
		return -1;
	buf[n] = '\0';
	*out = buf;
	*len = n;
	*status = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
	return 0;
}

int spawn_wait(char *const argv[], int *status) {
	pid_t pid = fork();
	if (pid < 0) {
		perror("fork error");
		return -1;
	}
	if (pid == 0) {
		if (spawn_drop() < 0)
			_exit(127);
		signal(SIGPIPE, SIG_DFL);
		execv(argv[0], argv);
		dprintf(STDERR_FILENO, "%s: %s\n", argv[0], strerror(errno));
		_exit(127);
	}
	int st = 0;
	while (waitpid(pid, &st, 0) < 0 && errno == EINTR)
		;
	*status = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
	return 0;
}
