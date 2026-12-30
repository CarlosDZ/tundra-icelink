#ifndef ICELINK_NETMAP_H
#define ICELINK_NETMAP_H

#include "ipout.h"
#include "model.h"

#define NETMAP_NODES 160
#define NETMAP_ROWS 128
#define NETMAP_SHOWN 6
#define NETMAP_LABEL 136
#define NETMAP_KEY (MODEL_SSID + MODEL_NAME + 4)
#define NETMAP_BARS 4

enum node_kind {
	NODE_IFACE,
	NODE_NET,
	NODE_INTERNET,
	NODE_TOR,
	NODE_FOUND,
	NODE_MORE,
	NODE_VIRT,
	NODE_MEMBER,
};

struct node {
	enum node_kind kind;
	int ifi, ref, row, x, y, w, pad, last, alert, bars;
	char label[NETMAP_LABEL], info[NETMAP_LABEL], key[NETMAP_KEY];
	char marks[NETMAP_LABEL], num[8];
};

struct netmap_in {
	const struct model *m;
	const struct m_virt *virt;
	int nvirt, tab;
	char (*more)[MODEL_NAME];
	int nmore;
	char (*scanning)[MODEL_NAME];
	int nscanning;
};

struct netmap {
	struct node n[NETMAP_NODES];
	int nn, nrows, height;
	int first[NETMAP_ROWS], len[NETMAP_ROWS];
};

void netmap_build(const struct netmap_in *in, struct netmap *map);
int netmap_find(const struct netmap *map, const char *key);
int netmap_near(const struct netmap *map, int row, int x);
void netmap_name(const char *enc, char *out, size_t size);
void netmap_mac_as(const char *device, const char *vendor, char *out,
                   size_t size);
int netmap_level(int dbm);
void netmap_marks(const char *marks, char *out, size_t size);
void netmap_ssid(const char *safe, const char *raw, char *out, size_t size);
int netmap_is_wifi(const struct model *m, const char *iface);
int netmap_found(const struct model *m, int ifi, int *idx, int max);

int netmap_tor(const struct model *m, const char *iface);

#endif
