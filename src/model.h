#ifndef ICELINK_MODEL_H
#define ICELINK_MODEL_H

#include "proto.h"
#include "rulemodel.h"
#include "tormodel.h"

#define MODEL_IFACES 16
#define MODEL_ALERTS 32
#define MODEL_PENDING 16
#define MODEL_NAME (PROTO_TOKEN + 1)
#define MODEL_SSID (3 * 32 + 1)
#define MODEL_ERROR 128
#define MODEL_NETS 96
#define MODEL_PROFILES 64
#define MODEL_KV 24
#define MODEL_VALUE 256
#define MODEL_KEYS 40
#define MODEL_BASES 8
#define MODEL_RENAMES 16
#define MODEL_VENDORS 96

enum req {
	REQ_OTHER,
	REQ_STATUS,
	REQ_ALERTS,
	REQ_NETWORKS,
	REQ_NEW,
	REQ_AIRPLANE,
	REQ_PROFILES,
	REQ_PROFILE,
	REQ_KEYS,
	REQ_BASE,
	REQ_SAVE,
	REQ_RENAME,
	REQ_DELETE,
	REQ_FINGERPRINT,
	REQ_TOR,
	REQ_TOR_SET,
	REQ_IDENTITY,
	REQ_CIRCUITS,
	REQ_MOAT,
	REQ_CAPTCHA,
	REQ_SOLVE,
	REQ_RULES,
	REQ_RULE_ADD,
	REQ_RULE_SET,
	REQ_RULE_DELETE,
	REQ_RULE_ORDER,
	REQ_OUT,
	REQ_ONION,
	REQ_VENDORS,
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
	MODEL_DETAIL = 256,
	MODEL_KEYS_CHANGED = 512,
	MODEL_BASE_CHANGED = 1024,
	MODEL_RENAMED = 2048,
	MODEL_PROFILES_STALE = 4096,
	MODEL_FINGERPRINT = 8192,
	MODEL_SAVED = 16384,
	MODEL_TOR = 1 << 15,
	MODEL_CIRCUITS = 1 << 16,
	MODEL_MOAT = 1 << 17,
	MODEL_CAPTCHA = 1 << 18,
	MODEL_TOR_STALE = 1 << 19,
	MODEL_IDENTITY = 1 << 20,
	MODEL_RULES = 1 << 21,
	MODEL_RULES_STALE = 1 << 22,
	MODEL_RULE_SAVED = 1 << 23,
	MODEL_RULE_DONE = 1 << 24,
	MODEL_VENDORS_CHANGED = 1 << 25,
};

struct m_iface {
	char name[MODEL_NAME], state[MODEL_NAME], profile[MODEL_NAME];
	char address[MODEL_NAME], ssid[MODEL_SSID], bssid[MODEL_NAME];
	char trusted[MODEL_NAME], radio[MODEL_NAME], kind[MODEL_NAME];
	char mac[MODEL_NAME], mac_kind[MODEL_NAME], mac_vendor[MODEL_VALUE];
	char security[MODEL_NAME], gateway[MODEL_NAME], dns[MODEL_VALUE];
	char tor[MODEL_NAME], tor_bridge[MODEL_NAME], tor_from[MODEL_NAME];
	char base_tor[MODEL_NAME], base_mac[MODEL_NAME];
	char base_mac_vendor[MODEL_VALUE], ssid_safe[MODEL_VALUE];
	char ssid_marks[MODEL_VALUE], mac_device[MODEL_NAME];
	char base_mac_device[MODEL_NAME];
	int signal, bars, channel, up, lease, tor_progress, scanning;
};

struct m_net {
	char iface[MODEL_NAME], ssid[MODEL_SSID], bssid[MODEL_NAME];
	char security[MODEL_NAME], profile[MODEL_NAME];
	char ssid_safe[MODEL_VALUE], ssid_marks[MODEL_VALUE];
	int freq, signal, hidden;
};

struct m_prof {
	char name[MODEL_NAME], iface[MODEL_NAME], ssid[MODEL_SSID];
	char security[MODEL_NAME], mac[MODEL_NAME], tor[MODEL_NAME];
	char autoconnect[MODEL_NAME], trusted[MODEL_NAME], errkey[MODEL_NAME];
	char mac_device[MODEL_NAME], mac_vendor[MODEL_NAME];
	char error[MODEL_ERROR];
	int invalid;
};

struct m_kv {
	char key[MODEL_NAME], value[MODEL_VALUE];
};

struct m_detail {
	char name[MODEL_NAME], errkey[MODEL_NAME], error[MODEL_ERROR];
	struct m_kv kv[MODEL_KV];
	int n, invalid;
};

struct m_key {
	char name[MODEL_NAME], file[MODEL_NAME], values[MODEL_VALUE];
	char free[MODEL_NAME];
	int required;
};

struct m_vendor {
	char name[MODEL_NAME], devices[MODEL_NAME];
	int prefixes;
};

struct m_rename {
	char from[MODEL_NAME], to[MODEL_NAME];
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
	struct m_detail detail, stage_detail;
	int has_stage_detail;
	struct m_key keys[MODEL_KEYS], stage_key[MODEL_KEYS];
	int nkey, nstage_keys;
	struct m_detail bases[MODEL_BASES], stage_base[MODEL_BASES];
	int nbase, nstage_bases;
	struct m_rename ren[MODEL_RENAMES];
	int nren;
	struct m_vendor vendors[MODEL_VENDORS], stage_vendor[MODEL_VENDORS];
	int nvendor, nstage_vendors;
	char fingerprint[MODEL_VALUE];
	int nscan, nstage_scans;
	enum req pending[MODEL_PENDING];
	int npending, online;
	enum req answered;
	char error[MODEL_ERROR], created[MODEL_NAME], scanned[MODEL_NAME];
	struct torstate t;
	struct rulestate w;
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
const struct m_key *model_key(const struct model *m, const char *file,
                              const char *name);
const char *model_kv(const struct m_detail *d, const char *key);
const struct m_vendor *model_vendor(const struct model *m, const char *name);
int model_vendor_makes(const struct m_vendor *v, const char *device);
void model_detail_line(struct m_detail *d, const char *line);
int model_tor_line(struct model *m, enum req head, const char *line);
int model_tor_event(struct model *m, const char *what, const char *rest);
int model_tor_answer(struct model *m, enum req r, int ok);
void model_tor_reset(struct model *m);
int model_rule_line(struct model *m, enum req head, const char *line);
int model_rule_answer(struct model *m, enum req r, int ok);
void model_rule_reset(struct model *m);
const struct m_rule *model_rule(const struct model *m, const char *id);
int model_rule_req(enum req r);
void model_rule_format(const struct m_rule *x, char *out, size_t size);
const struct m_circ *model_circuit(const struct model *m, const char *id);

#endif
