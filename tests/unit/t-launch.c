#include "call.c"
#include "ipout.c"
#include "launch.c"
#include "model.c"
#include "modelrule.c"
#include "modeltor.c"
#include "netd.c"
#include "netmap.c"
#include "proto.c"
#include "spawn.c"
#include "sub.c"
#include "subnet.c"
#include "subprof.c"
#include "subrule.c"
#include "subtor.c"
#include "term.c"
#include "test.h"
#include "text.c"
#include "torfind.c"
#include "width.c"

static int valid(enum launch_kind kind, char **argv) {
	int argc = 0;
	while (argv[argc])
		argc++;
	return launch_valid(kind, argc, argv);
}

int main(void) {
	char *show[] = {"link", "show", NULL};
	CHECK(valid(LAUNCH_IP, show), "tundra-ip link show runs");
	char *verbose[] = {"addr", "show", "--verbose", NULL};
	CHECK(valid(LAUNCH_IP, verbose), "and addr show --verbose");
	char *routes[] = {"route", "show", NULL};
	CHECK(valid(LAUNCH_IP, routes), "and route show");
	char *mac[] = {"link", "set", "mac", "02:00:00:00:00:01", "on", "lo", NULL};
	CHECK(!valid(LAUNCH_IP, mac), "a tundra-ip that changes is refused");
	char *more[] = {"link", "show", "--verbose", "x", NULL};
	CHECK(!valid(LAUNCH_IP, more), "an extra argument is refused");
	char *none[] = {NULL};
	CHECK(!valid(LAUNCH_IP, none), "nothing is refused");
	char *status[] = {"status", NULL};
	CHECK(!valid(LAUNCH_SUDO, status),
	      "sudo for a subcommand that needs no root is refused");
	char *rule[] = {"rule", "add", "in", "allow", "port", "22", NULL};
	char *out[] = {"out", "allow", NULL}, *rules[] = {"rules", NULL};
	CHECK(valid(LAUNCH_SUDO, rule) && valid(LAUNCH_SUDO, out) &&
	          !valid(LAUNCH_SUDO, rules),
	      "and for what networkd may ask root");
	char *unknown[] = {"rm", "-rf", "/", NULL};
	CHECK(!valid(LAUNCH_SUDO, unknown), "sudo for anything else is refused");
	char *ctl[] = {"link", "show\n", NULL};
	CHECK(!valid(LAUNCH_IP, ctl), "a control character is refused");
	CHECK(!launch_valid((enum launch_kind)9, 2, show), "an unknown kind too");

	struct launch_paths p = {"/usr/bin/sudo", "/usr/bin/icelink",
	                         "/usr/bin/tundra-ip"};
	char *argv[LAUNCH_ARGS + 5];
	char *base[] = {"base", "set", "wlp3s0", "tor", "on"};
	int n = launch_argv(&p, LAUNCH_SUDO, LAUNCH_ASKPASS, 5, base, argv);
	CHECK(n == 9 && !strcmp(argv[0], "/usr/bin/sudo") &&
	          !strcmp(argv[1], "-A") && !strcmp(argv[2], "--") &&
	          !strcmp(argv[3], "/usr/bin/icelink") &&
	          !strcmp(argv[4], "base") && !argv[9],
	      "sudo -A -- icelink and the subcommand");
	n = launch_argv(&p, LAUNCH_SUDO, 0, 5, base, argv);
	CHECK(n == 8 && strcmp(argv[1], "-A"), "without askpass, plain sudo");
	n = launch_argv(&p, LAUNCH_IP, 0, 2, show, argv);
	CHECK(n == 3 && !strcmp(argv[0], "/usr/bin/tundra-ip") &&
	          !strcmp(argv[1], "link") && !argv[3],
	      "tundra-ip by its path");

	char msg[] = "link\0show\0";
	char *args[LAUNCH_ARGS];
	CHECK(launch_split(msg, sizeof(msg) - 1, args) == 2 &&
	          !strcmp(args[1], "show"),
	      "a request splits at each NUL");
	CHECK(launch_split(msg, 3, args) < 0, "a request cut in a word is refused");
	return test_summary();
}
