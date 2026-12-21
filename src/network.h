#ifndef ICELINK_NETWORK_H
#define ICELINK_NETWORK_H

#include "app.h"

void network_open(struct app *a, int64_t now, struct acts *out);
void network_key(struct app *a, const struct key *k, int64_t now,
                 struct acts *out);
void network_click(struct app *a, enum zone_kind kind, int ref, int64_t now,
                   struct acts *out);
void network_changed(struct app *a, int changed, int64_t now, struct acts *out);
void network_ip(struct app *a, enum ip_query q, const char *text);
void network_tick(struct app *a, int64_t now, struct acts *out);
int network_next_ms(const struct app *a, int64_t now);
void network_map(const struct app *a, struct netmap *map);
int network_cursor(const struct app *a, const struct netmap *map);

#endif
