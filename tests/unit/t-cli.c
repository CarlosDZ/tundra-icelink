#include "cli.c"
#include "test.h"

static enum cli_mode parse(char **argv) {
	int argc = 0;
	while (argv[argc])
		argc++;
	return cli_parse(argc, argv);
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

	char *unknown[] = {"icelink", "-x", NULL};
	CHECK(parse(unknown) == CLI_USAGE, "an unknown option is usage");
	char *late[] = {"icelink", "--version", "x", NULL};
	CHECK(parse(late) == CLI_USAGE, "--version takes nothing after it");

	return test_summary();
}
