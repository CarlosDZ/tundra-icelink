#ifndef ICELINK_MODEL_H
#define ICELINK_MODEL_H

#include "proto.h"

#define MODEL_IFACES 16
#define MODEL_ALERTS 32
#define MODEL_PENDING 16
#define MODEL_NAME (PROTO_TOKEN + 1)
#define MODEL_SSID (3 * 32 + 1)
#define MODEL_ERROR 128

enum req { REQ_OTHER, REQ_STATUS, REQ_ALERTS };

enum {
	MODEL_IFACES_CHANGED = 1,
	MODEL_ALERTS_CHANGED = 2,
	MODEL_STATUS_STALE = 4,
	MODEL_FAILED = 8,
};

struct m_iface {
	char name[MODEL_NAME], state[MODEL_NAME], profile[MODEL_NAME];
	char address[MODEL_NAME], ssid[MODEL_SSID], bssid[MODEL_NAME];
};

struct m_alert {
	unsigned id;
	int level;
	char profile[MODEL_NAME], iface[MODEL_NAME];
};

struct model {
	struct m_iface ifs[MODEL_IFACES], stage[MODEL_IFACES];
	int nif, nstage;
	struct m_alert al[MODEL_ALERTS];
	int nal;
	enum req pending[MODEL_PENDING];
	int npending, online;
	char error[MODEL_ERROR];
};

void model_init(struct model *m);
void model_sent(struct model *m, enum req r);
int model_line(struct model *m, const char *line);
void model_offline(struct model *m);
int model_alerted(const struct model *m, const char *iface,
                  const char *profile);

#endif
