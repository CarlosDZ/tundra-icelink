#ifndef ICELINK_IPOUT_H
#define ICELINK_IPOUT_H

#define VIRT_MAX 32
#define VIRT_NAME 32
#define VIRT_ADDRS 4
#define VIRT_ROUTES 4
#define VIRT_ITEM 64

struct m_virt {
	char name[VIRT_NAME], state[VIRT_NAME], mac[VIRT_NAME];
	char kind[VIRT_NAME], by[VIRT_NAME], master[VIRT_NAME];
	char addr[VIRT_ADDRS][VIRT_ITEM], route[VIRT_ROUTES][VIRT_ITEM];
	int naddr, nroute;
};

int ipout_links(const char *text, struct m_virt *v, int max);
void ipout_addrs(const char *text, struct m_virt *v, int n);
void ipout_routes(const char *text, struct m_virt *v, int n);

#endif
