#ifndef ICELINK_CLI_H
#define ICELINK_CLI_H

#include <stdio.h>

enum cli_mode { CLI_TUI, CLI_VERSION, CLI_HELP, CLI_USAGE };

enum cli_mode cli_parse(int argc, char **argv);
void cli_usage(FILE *f);

#endif
