#ifndef ICELINK_SUBNET_H
#define ICELINK_SUBNET_H

#include "ipout.h"
#include "sub.h"

#define SUBNET_SCAN_MS 15000

void subnet_networks_format(const struct model *m, const char *iface,
                            struct buf *out);
void subnet_virtual_format(const struct m_virt *v, int n, struct buf *out);
int subnet_iface_ok(const char *s);
int subnet_secret(const char *ssid, char *out, size_t size);
int subnet_networks(const struct run_env *env, char **args, int n);
int subnet_scan(const struct run_env *env, char **args, int n);
int subnet_connect(const struct run_env *env, char **args, int n);
int subnet_disconnect(const struct run_env *env, char **args, int n);
int subnet_wifi(const struct run_env *env, char **args, int n);
int subnet_virtual(const struct run_env *env, char **args, int n);

#endif
