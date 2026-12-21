#ifndef ICELINK_MODEL_H
#define ICELINK_MODEL_H

#include "proto.h"

#define MODEL_IFACES 16
#define MODEL_ALERTS 32
#define MODEL_PENDING 16
#define MODEL_NAME (PROTO_TOKEN + 1)
#define MODEL_SSID (3 * 32 + 1)
#define MODEL_ERROR 128
#define MODEL_NETS 96
#define MODEL_PROFILES 64

enum req {
	REQ_OTHER,
	REQ_STATUS,
	REQ_ALERTS,
	REQ_NETWORKS,
	REQ_NEW,
	REQ_AIRPLANE,
	REQ_PROFILES,
};

enum {
	MODEL_IFACES_CHANGED = 1,
	MODEL_ALERTS_CHANGED = 2,
	MODEL_STATUS_STALE = 4,
	MODEL_FAILED = 8,
	MODEL_NETWORKS_CHANGED = 16,
	MODEL_NETWORKS_STALE = 32,
	MODEL_CREATED = 64,
	MODEL_PROFILES_CHANGED = 128,
};

struct m_iface {
	char name[MODEL_NAME], state[MODEL_NAME], profile[MODEL_NAME];
	char address[MODEL_NAME], ssid[MODEL_SSID], bssid[MODEL_NAME];
	char trusted[MODEL_NAME], radio[MODEL_NAME];
};

struct m_net {
	char iface[MODEL_NAME], ssid[MODEL_SSID], bssid[MODEL_NAME];
	char security[MODEL_NAME], profile[MODEL_NAME];
	int freq, signal;
};

struct m_prof {
	char name[MODEL_NAME], iface[MODEL_NAME], ssid[MODEL_SSID];
	char security[MODEL_NAME], mac[MODEL_NAME], tor[MODEL_NAME];
	char autoconnect[MODEL_NAME], trusted[MODEL_NAME], errkey[MODEL_NAME];
	char error[MODEL_ERROR];
	int invalid;
};

struct m_scan {
	char iface[MODEL_NAME];
	long age;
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
	struct m_net nets[MODEL_NETS], nstage_net[MODEL_NETS];
	int nnet, nstage_nets;
	struct m_scan scans[MODEL_IFACES], stage_scan[MODEL_IFACES];
	struct m_prof profs[MODEL_PROFILES], stage_prof[MODEL_PROFILES];
	int nprof, nstage_profs;
	int nscan, nstage_scans;
	enum req pending[MODEL_PENDING];
	int npending, online;
	enum req answered;
	char error[MODEL_ERROR], created[MODEL_NAME], scanned[MODEL_NAME];
};

void model_init(struct model *m);
void model_sent(struct model *m, enum req r);
int model_line(struct model *m, const char *line);
void model_offline(struct model *m);
int model_alerted(const struct model *m, const char *iface,
                  const char *profile);
const struct m_iface *model_iface(const struct model *m, const char *name);
long model_scan_age(const struct model *m, const char *iface);
const struct m_prof *model_profile(const struct model *m, const char *name);

#endif
