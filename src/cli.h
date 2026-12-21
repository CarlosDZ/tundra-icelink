#ifndef ICELINK_CLI_H
#define ICELINK_CLI_H

#include <stdio.h>

enum cli_mode { CLI_TUI, CLI_SUB, CLI_VERSION, CLI_HELP, CLI_USAGE };

struct cli {
	int sub;
	char **args;
	int nargs;
};

enum cli_mode cli_parse(int argc, char **argv, struct cli *c);
void cli_usage(FILE *f);

#endif
