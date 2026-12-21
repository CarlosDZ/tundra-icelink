#include <stdio.h>

#include "cli.h"

int main(int argc, char **argv) {
	switch (cli_parse(argc, argv)) {
	case CLI_VERSION:
		printf("tundra-icelink %s\n", TUNDRA_ICELINK_VERSION);
		return 0;
	case CLI_HELP:
		cli_usage(stdout);
		return 0;
	case CLI_USAGE:
		cli_usage(stderr);
		return 2;
	case CLI_TUI:
		break;
	}
	fprintf(stderr, "icelink: no interface yet\n");
	return 1;
}
