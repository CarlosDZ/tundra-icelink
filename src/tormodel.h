#ifndef ICELINK_TORMODEL_H
#define ICELINK_TORMODEL_H

#include <stddef.h>

#include "proto.h"

#define TOR_WORD 32
#define TOR_NAME (PROTO_TOKEN + 1)
#define TOR_HOPS 8
#define TOR_FP 48
#define TOR_NICK 24
#define TOR_TEXT 256
#define TOR_REASON 128
#define TOR_CIRCUITS 48
#define TOR_CHUNK 768
#define TOR_CHUNKS 160

struct m_tor {
	char state[TOR_WORD], iface[TOR_NAME], bridge[TOR_WORD], from[TOR_WORD];
	char guards[TOR_WORD];
	int progress, known;
};

struct m_hop {
	char fp[TOR_FP], name[TOR_NICK], cc[4];
};

struct m_circ {
	char id[TOR_WORD], state[TOR_WORD], purpose[TOR_WORD];
	char program[TOR_TEXT], target[TOR_TEXT];
	char program_marks[TOR_REASON], target_marks[TOR_REASON];
	struct m_hop hop[TOR_HOPS];
	int nhop, pq;
};

enum moat_state {
	MOAT_IDLE,
	MOAT_ASKING,
	MOAT_CAPTCHA,
	MOAT_SOLVING,
	MOAT_DONE,
	MOAT_FAILED,
};

struct m_moat {
	enum moat_state state;
	int wrong, bridges;
	char reason[TOR_REASON], profile[TOR_NAME];
};

struct m_captcha {
	char b64[TOR_CHUNKS * TOR_CHUNK];
	short len[TOR_CHUNKS];
	int got, total, done, serial;
};

struct torstate {
	struct m_tor tor, stage_tor;
	int has_stage_tor;
	struct m_circ circ[TOR_CIRCUITS], stage[TOR_CIRCUITS];
	int ncirc, nstage;
	struct m_moat moat;
	struct m_captcha cap;
	char wait[TOR_REASON];
};

#endif
