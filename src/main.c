#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "cli.h"
#include "launch.h"
#include "netd.h"
#include "sandbox.h"
#include "sub.h"
#include "tui.h"

static const char *setting(const char *name, const char *fallback) {
#ifdef ICELINK_TEST
	const char *v = getenv(name);
	if (v)
		return v;
#else
	(void)name;
#endif
	return fallback;
}

static int in_frost(void) {
	const char *term = getenv("TERM");
	return term && !strcmp(term, "frost");
}

static int confine(struct launcher *l) {
	struct launch_paths p = {setting("ICELINK_SUDO", TUNDRA_SUDO_PATH),
	                         setting("ICELINK_SELF", TUNDRA_ICELINK_PATH),
	                         setting("ICELINK_IP", TUNDRA_IP_PATH)};
	if (launch_start(l, &p) < 0 || sandbox_enter() < 0) {
		fprintf(stderr, "icelink: cannot confine itself\n");
		return -1;
	}
	return 0;
}

static int relaunch(struct launcher *l, int argc, char **argv) {
	int status;
	if (launch_run(l, LAUNCH_SUDO, 0, argc, argv, NULL, 0, &status) < 0) {
		fprintf(stderr, "icelink: cannot run sudo\n");
		return 1;
	}
	return status;
}

int main(int argc, char **argv) {
	static struct launcher l = {-1, -1};
	struct cli c;
	struct run_env env = {setting("ICELINK_NETD", NETD_PATH), &l,
	                      setting("ICELINK_SHARE", TUNDRA_ICELINK_SHARE)};
	int rc;
	switch (cli_parse(argc, argv, &c)) {
	case CLI_VERSION:
		printf("tundra-icelink %s\n", TUNDRA_ICELINK_VERSION);
		return 0;
	case CLI_HELP:
		cli_usage(stdout);
		return 0;
	case CLI_USAGE:
		cli_usage(stderr);
		return 2;
	case CLI_SUB:
		if (confine(&l) < 0)
			return 1;
		if (subs[c.sub].root == ROOT_ALWAYS && getuid() != 0)
			rc = relaunch(&l, argc - 1, argv + 1);
		else
			rc = subs[c.sub].run(&env, c.args, c.nargs);
		if (rc == SUB_ROOT)
			rc = relaunch(&l, argc - 1, argv + 1);
		launch_stop(&l);
		return rc;
	case CLI_TUI:
		break;
	}
#ifdef ICELINK_TEST
	const char *size = getenv("ICELINK_HEADLESS");
	int w, h;
	if (size && sscanf(size, "%dx%d", &w, &h) == 2) {
		if (confine(&l) < 0)
			return 1;
		rc = tui_headless(&env, w, h);
		launch_stop(&l);
		return rc;
	}
#endif
	if (!in_frost()) {
		fprintf(stderr, "icelink: the interface needs frost; elsewhere, its "
		                "subcommands:\n");
		sub_usage(stderr, "  icelink ");
		return 1;
	}
	if (confine(&l) < 0)
		return 1;
	rc = tui_run(&env);
	launch_stop(&l);
	return rc;
}
