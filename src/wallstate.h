#ifndef ICELINK_WALLSTATE_H
#define ICELINK_WALLSTATE_H

#include "model.h"

#define WALL_KEY (RULE_TEXT + 8)
#define WALL_MSG 256
#define WALL_KEYS 7
#define WALL_TEXT RULE_TEXT
#define WALL_OPTIONS 24
#define WALL_ROWS RULE_MAX
#define WALL_AGAIN (REQ_ONION - REQ_RULE_ADD + 1)

enum wall_mode { WM_NONE, WM_TEXT, WM_CHOOSE };

struct rdraft {
	int on, is_new, warned, row, choice, len;
	enum wall_mode mode;
	char id[RULE_WORD], dir[RULE_WORD];
	char kv[WALL_KEYS][RULE_TEXT], orig[WALL_KEYS][RULE_TEXT];
	char err_key[RULE_WORD], err[MODEL_ERROR];
	char text[WALL_TEXT];
};

struct wallview {
	int opened, col, row[2], order, len, msg_err;
	char cur[2][WALL_KEY], armed[WALL_KEY];
	char text[8], msg[WALL_MSG];
	char again[WALL_AGAIN][PROTO_LINE];
	struct rdraft d;
};

#endif
