#ifndef ICELINK_LAUNCH_H
#define ICELINK_LAUNCH_H

#include <stddef.h>
#include <sys/types.h>

#define LAUNCH_ARGS 32
#define LAUNCH_ARG 255
#define LAUNCH_MSG 4096
#define LAUNCH_OUT (16 << 10)

enum launch_kind { LAUNCH_SUDO = 1, LAUNCH_IP };

enum { LAUNCH_ASKPASS = 1, LAUNCH_CAPTURE = 2 };

struct launcher {
	pid_t pid;
	int fd;
};

struct launch_paths {
	const char *sudo, *icelink, *ip;
};

int launch_valid(enum launch_kind kind, int argc, char *const argv[]);
int launch_argv(const struct launch_paths *p, enum launch_kind kind, int flags,
                int argc, char *const argv[], char **out);
int launch_start(struct launcher *l, const struct launch_paths *p);
int launch_send(struct launcher *l, enum launch_kind kind, int flags, int argc,
                char *const argv[]);
int launch_recv(struct launcher *l, char *out, size_t size, int *status);
int launch_run(struct launcher *l, enum launch_kind kind, int flags, int argc,
               char *const argv[], char *out, size_t size, int *status);
void launch_stop(struct launcher *l);

#endif
