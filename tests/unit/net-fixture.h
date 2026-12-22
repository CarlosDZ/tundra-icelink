#ifndef ICELINK_NET_FIXTURE_H
#define ICELINK_NET_FIXTURE_H

static const char *const fx_status[] = {
    "iface enp8s0 state connected profile 100-casa address 10.79.0.100/24 "
    "trusted yes override - alert 7 ssid - bssid - radio -",
    "iface wlp3s0 state connected profile 500-cafe address 10.80.0.119/24 "
    "trusted no override - alert - ssid cafe bssid 02:00:00:00:01:00 radio on",
    "OK",
    NULL,
};

static const char *const fx_alerts[] = {
    "ALERT 7 100-casa alert 111/8 stop by tundra-blueice-arp on enp8s0 ts "
    "1762171512.347 reply force,disconnect info case D -- gateway changed "
    "its MAC",
    "OK",
    NULL,
};

static const char *const fx_networks[] = {
    "scan wlp3s0 age 12",
    "network wlp3s0 ssid cafe bssid 02:00:00:00:01:00 freq 2437 signal -48 "
    "security wpa2 profile 500-cafe",
    "network wlp3s0 ssid Hotel%20Sol bssid 02:00:00:00:02:00 freq 5180 "
    "signal -70 security wpa2 profile -",
    "network wlp3s0 ssid Libre bssid 02:00:00:00:03:00 freq 2412 signal -60 "
    "security open profile -",
    "network wlp3s0 ssid Casa%20Ana bssid 02:00:00:00:04:00 freq 2462 "
    "signal -80 security wpa3 profile 510-ana",
    "network wlp3s0 ssid Uni bssid 02:00:00:00:05:00 freq 2437 signal -55 "
    "security enterprise profile -",
    "network wlp3s0 ssid Libre bssid 02:00:00:00:06:00 freq 2412 signal -52 "
    "security open profile -",
    "network wlp3s0 ssid - bssid 02:00:00:00:07:00 freq 2412 signal -66 "
    "security wpa2 profile -",
    "network wlp3s0 ssid Bar bssid 02:00:00:00:08:00 freq 2412 signal -77 "
    "security wpa2 profile -",
    "network wlp3s0 ssid Old bssid 02:00:00:00:09:00 freq 2412 signal -85 "
    "security wep profile -",
    "OK",
    NULL,
};

static inline void fx_feed(struct model *m, enum req r,
                           const char *const *lines) {
	model_sent(m, r);
	for (int i = 0; lines[i]; i++)
		model_line(m, lines[i]);
}

#endif
