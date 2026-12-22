#include "call.c"
#include "ipout.c"
#include "launch.c"
#include "model.c"
#include "modelrule.c"
#include "modeltor.c"
#include "netd.c"
#include "netmap.c"
#include "proto.c"
#include "spawn.c"
#include "sub.c"
#include "subnet.c"
#include "subprof.c"
#include "subrule.c"
#include "subtor.c"
#include "term.c"
#include "test.h"
#include "text.c"
#include "torfind.c"
#include "width.c"

#include "net-fixture.h"

static struct model m;

int main(void) {
	CHECK(subnet_iface_ok("wlp3s0") && subnet_iface_ok("br-1.2"),
	      "an interface name");
	CHECK(!subnet_iface_ok("") && !subnet_iface_ok("a b") &&
	          !subnet_iface_ok("abcdefghijklmnop"),
	      "empty, with a space or too long is not");

	model_init(&m);
	fx_feed(&m, REQ_NETWORKS, fx_networks);
	struct buf out = {0};
	subnet_networks_format(&m, "wlp9s0", &out);
	CHECK(out.n == 0, "another interface gives nothing");
	subnet_networks_format(&m, NULL, &out);
	CHECK(out.s && !strncmp(out.s,
	                        "scan wlp3s0 12\nnetwork wlp3s0 02:00:00:00:01:00 "
	                        "2437 -48 wpa2 500-cafe cafe\n",
	                        strlen("scan wlp3s0 12\nnetwork wlp3s0 "
	                               "02:00:00:00:01:00 2437 -48 wpa2 500-cafe "
	                               "cafe\n")),
	      "a scan line, then its networks, the name last");
	CHECK(out.s && strstr(out.s, " wpa2 - -\n"), "a hidden one has - as name");
	buf_free(&out);

	model_init(&m);
	model_sent(&m, REQ_NETWORKS);
	model_line(&m, "scan wlp3s0 age -");
	model_line(&m, "OK");
	out = (struct buf){0};
	subnet_networks_format(&m, NULL, &out);
	CHECK(out.s && !strcmp(out.s, "scan wlp3s0 -\n"),
	      "before the first scan, no age");
	buf_free(&out);

	struct m_virt v[2] = {0};
	snprintf(v[0].name, VIRT_NAME, "docker0");
	snprintf(v[0].kind, VIRT_NAME, "bridge");
	snprintf(v[0].state, VIRT_NAME, "UP");
	snprintf(v[0].addr[0], VIRT_ITEM, "172.17.0.1/16");
	snprintf(v[0].addr[1], VIRT_ITEM, "fd00::1/64");
	v[0].naddr = 2;
	snprintf(v[1].name, VIRT_NAME, "veth1");
	snprintf(v[1].state, VIRT_NAME, "DOWN");
	snprintf(v[1].master, VIRT_NAME, "docker0");
	out = (struct buf){0};
	subnet_virtual_format(v, 2, &out);
	CHECK(out.s && !strcmp(out.s, "docker0 bridge UP - - "
	                              "172.17.0.1/16,fd00::1/64\n"
	                              "veth1 - DOWN docker0 - -\n"),
	      "one line per virtual, - for what it lacks");
	buf_free(&out);
	return test_summary();
}
