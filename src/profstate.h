#ifndef ICELINK_PROFSTATE_H
#define ICELINK_PROFSTATE_H

#include "model.h"

#define PROF_MSG 256
#define PROF_TEXT 64
#define PROF_PASS 63
#define PROF_ROWKEY (MODEL_NAME + 2)
#define PROF_OPTIONS (MODEL_VENDORS + 4)

enum prof_field { PF_NONE, PF_RENAME, PF_ORDER, PF_NEW };

enum edit_mode { EM_NONE, EM_TEXT, EM_LIST };

struct draft {
	int on, is_new, is_base, warned, loaded, broken;
	char target[MODEL_NAME];
	struct m_kv kv[MODEL_KV], orig[MODEL_KV];
	int n, norig;
	char extra[MODEL_KV][MODEL_NAME];
	int nextra;
	char pass[PROF_PASS + 1];
	int passlen, pass_set, pass_drop, show;
	char err_key[MODEL_NAME], err[MODEL_ERROR];
	int row;
	enum edit_mode mode;
	char text[MODEL_VALUE];
	int len, choice;
};

struct profview {
	char cur[PROF_ROWKEY], armed[PROF_ROWKEY];
	int row;
	enum prof_field field;
	char text[PROF_TEXT];
	int len, choice;
	char msg[PROF_MSG];
	int msg_err;
	struct draft d;
};

#endif
