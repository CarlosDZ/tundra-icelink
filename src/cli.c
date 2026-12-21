#include <string.h>

#include "cli.h"
#include "sub.h"

enum cli_mode cli_parse(int argc, char **argv, struct cli *c) {
	memset(c, 0, sizeof(*c));
	if (argc == 1)
		return CLI_TUI;
	if (argc == 2 && strcmp(argv[1], "--version") == 0)
		return CLI_VERSION;
	if (argc == 2 &&
	    (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0))
		return CLI_HELP;
	int used, s = sub_match(argc - 1, argv + 1, &used);
	if (s < 0)
		return CLI_USAGE;
	c->sub = s;
	c->args = argv + 1 + used;
	c->nargs = argc - 1 - used;
	for (int i = 0; i < c->nargs; i++)
		if (!c->args[i][0])
			return CLI_USAGE;
	if (c->nargs < subs[s].min || c->nargs > subs[s].max)
		return CLI_USAGE;
	return CLI_SUB;
}

void cli_usage(FILE *f) {
	fprintf(f, "usage: icelink\n");
	sub_usage(f, "       icelink ");
	fprintf(f, "       icelink --version\n");
}
