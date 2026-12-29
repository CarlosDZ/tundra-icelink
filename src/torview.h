#ifndef ICELINK_TORVIEW_H
#define ICELINK_TORVIEW_H

#include "tormodel.h"

#define TORV_MSG 160
#define TORV_SEARCH 48
#define TORV_ANSWER 32

enum torv_step { TV_NONE, TV_KIND, TV_PROFILE, TV_WAIT, TV_ANSWER };

struct torview {
	char cur[TOR_WORD], before[TOR_WORD];
	int hop, searching, slen, choice, alen, bfocus, bsel;
	char search[TORV_SEARCH + 1];
	enum torv_step step;
	char kind[TOR_WORD], profile[TOR_NAME], answer[TORV_ANSWER + 1];
	char msg[TORV_MSG];
	int msg_err;
};

#endif
