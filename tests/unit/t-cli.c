#include "call.c"
#include "cli.c"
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

static struct cli c;

static enum cli_mode parse(char **argv) {
	int argc = 0;
	while (argv[argc])
		argc++;
	return cli_parse(argc, argv, &c);
}

int main(void) {
	char *none[] = {"icelink", NULL};
	CHECK(parse(none) == CLI_TUI, "no arguments opens the interface");

	char *version[] = {"icelink", "--version", NULL};
	CHECK(parse(version) == CLI_VERSION, "--version");
	char *help[] = {"icelink", "-h", NULL};
	CHECK(parse(help) == CLI_HELP, "-h");
	char *longhelp[] = {"icelink", "--help", NULL};
	CHECK(parse(longhelp) == CLI_HELP, "--help");

	char *status[] = {"icelink", "status", NULL};
	CHECK(parse(status) == CLI_SUB && !strcmp(subs[c.sub].name, "status") &&
	          c.nargs == 0,
	      "status is a subcommand");
	char *extra[] = {"icelink", "status", "x", NULL};
	CHECK(parse(extra) == CLI_USAGE, "status takes no argument");
	char *nosub[] = {"icelink", "fly", NULL};
	CHECK(parse(nosub) == CLI_USAGE, "an unknown subcommand is usage");

	char *unknown[] = {"icelink", "-x", NULL};
	CHECK(parse(unknown) == CLI_USAGE, "an unknown option is usage");
	char *late[] = {"icelink", "--version", "x", NULL};
	CHECK(parse(late) == CLI_USAGE, "--version takes nothing after it");

	return test_summary();
}
