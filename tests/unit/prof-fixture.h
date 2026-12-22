#ifndef ICELINK_PROF_FIXTURE_H
#define ICELINK_PROF_FIXTURE_H

static const char *const pf_profiles[] = {
    "profile 100-casa interface enp8s0 autoconnect yes trusted yes ssid - "
    "security - mac - tor -",
    "profile 500-cafe interface wlp3s0 autoconnect yes trusted no ssid cafe "
    "security wpa2 mac random tor on",
    "profile 510-ana interface wlp3s0 autoconnect no trusted no ssid "
    "Casa%20Ana security wpa3 mac - tor -",
    "profile roto invalid key dns -- line 6: invalid dns: x",
    "OK",
    NULL,
};

static const char *const pf_bases[] = {
    "base enp8s0 metric 100 table - carrier-grace - wifi - mac - tor -",
    "base wlp3s0 metric 600 table - carrier-grace - wifi yes mac random tor -",
    "base enp9s0 invalid key metric -- line 2: invalid metric: x",
    "OK",
    NULL,
};

static const char *const pf_keys[] = {
    "key interface file profile required yes values *,enp8s0,wlp3s0 free "
    "interface",
    "key ssid file profile required no values - free text",
    "key security file profile required no values wpa3,wpa2,open free -",
    "key passphrase file profile required no values - free secret",
    "key address file profile required yes values dhcp free ipv4/prefix",
    "key gateway file profile required no values - free ipv4",
    "key dns file profile required no values lease free ipv4-list",
    "key autoconnect file profile required no values yes,no free -",
    "key trusted file profile required no values yes,no free -",
    "key mac file profile required no values keep,random,stable free mac",
    "key tor file profile required no values on,off free -",
    "key bridge file profile required no values snowflake,obfs4 free -",
    "key fingerprint file profile required no values - free text",
    "key metric file interfaces required no values - free number",
    "key table file interfaces required no values - free table",
    "key wifi file interfaces required no values yes,no free -",
    "key mac file interfaces required no values keep,random,stable free mac",
    "key tor file interfaces required no values on,off free -",
    "OK",
    NULL,
};

static const char *const pf_cafe[] = {
    "profile 500-cafe interface wlp3s0 ssid cafe security wpa2 passphrase set "
    "address dhcp gateway - dns lease autoconnect yes trusted no mac - tor - "
    "bridge -",
    "OK",
    NULL,
};

#endif
