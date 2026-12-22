#include "proto.c"
#include "test.h"

int main(void) {
	const char *st = "iface wlp3s0 state connected profile cafe address "
	                 "10.80.0.119/24 ssid caf%C3%A9 bssid 52:54:00:12:34:56";
	char v[PROTO_TOKEN + 1];
	CHECK(proto_word(st, 1, v, sizeof(v)) == 0 && !strcmp(v, "wlp3s0"),
	      "the second word");
	CHECK(proto_word(st, 40, v, sizeof(v)) < 0, "no word past the end");
	CHECK(proto_field(st, 2, "profile", v, sizeof(v)) == 0 &&
	          !strcmp(v, "cafe"),
	      "a field by its key");
	CHECK(proto_field(st, 2, "bssid", v, sizeof(v)) == 0 &&
	          !strcmp(v, "52:54:00:12:34:56"),
	      "the last field");
	CHECK(proto_field(st, 2, "cafe", v, sizeof(v)) < 0, "a value is not a key");
	CHECK(proto_field(st, 2, "mac", v, sizeof(v)) < 0, "a missing key");
	const char *bad = "profile x invalid -- state connected";
	CHECK(proto_field(bad, 3, "state", v, sizeof(v)) < 0,
	      "the free text after -- as a key holds no field");
	const char *dashes = "iface wlp3s0 ssid -- bssid 52:54:00:12:34:56";
	CHECK(proto_field(dashes, 2, "ssid", v, sizeof(v)) == 0 &&
	          !strcmp(v, "--") &&
	          proto_field(dashes, 2, "bssid", v, sizeof(v)) == 0 &&
	          !strcmp(v, "52:54:00:12:34:56"),
	      "a network called -- is a value, not the free text");
	const char *minus = "iface wlp3s0 ssid -x bssid 52:54:00:12:34:56";
	CHECK(proto_field(minus, 2, "ssid", v, sizeof(v)) == 0 &&
	          !strcmp(v, "-x") &&
	          proto_field(minus, 2, "bssid", v, sizeof(v)) == 0,
	      "a network called -x too");
	char tiny[4];
	CHECK(proto_field(st, 2, "profile", tiny, sizeof(tiny)) < 0,
	      "a value that does not fit");

	char d[64];
	CHECK(proto_decode("caf%C3%A9", d, sizeof(d)) == 5 &&
	          !strcmp(d, "caf\xc3\xa9"),
	      "%XX decodes");
	CHECK(proto_decode("a%2", d, sizeof(d)) < 0, "a cut escape");
	CHECK(proto_decode("a%00b", d, sizeof(d)) < 0, "no NUL inside");
	CHECK(proto_decode("%zz", d, sizeof(d)) < 0, "a bad escape");

	char e[64];
	CHECK(proto_encode("caf\xc3\xa9 1", 7, e, sizeof(e)) > 0 &&
	          !strcmp(e, "caf%C3%A9%201"),
	      "%XX encodes");
	CHECK(proto_encode("-", 1, e, sizeof(e)) > 0 && !strcmp(e, "%2D"),
	      "a lone dash is encoded");
	CHECK(proto_encode("a-b", 3, e, sizeof(e)) > 0 && !strcmp(e, "a-b"),
	      "a dash inside is kept");
	CHECK(proto_encode("--", 2, e, sizeof(e)) > 0 && !strcmp(e, "%2D-") &&
	          proto_encode("-x", 2, e, sizeof(e)) > 0 && !strcmp(e, "%2Dx"),
	      "a dash in front is encoded");

	CHECK(proto_is("OK", "OK") && proto_is("ERROR x", "ERROR") &&
	          !proto_is("OKAY", "OK"),
	      "the first word");
	const char *why =
	    proto_after("profile r invalid key k ssid -- -- why so", 3);
	CHECK(why && !strcmp(why, "why so"), "the free text after -- as a key");
	CHECK(!proto_after("profile r interface x", 2), "none without it");
	return test_summary();
}
