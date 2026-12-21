#include "ipout.c"
#include "test.h"

#include <string.h>

static const char links[] =
    "1 - lo            UNKNOWN 00:00:00:00:00:00 loopback  <>\n"
    "2 - enp8s0        UP      52:54:00:12:34:56 ethernet  <BROADCAST, "
    "MULTICAST>\n"
    "3 - docker0       DOWN    02:42:ac:11:00:01 ethernet  <BROADCAST, "
    "MULTICAST> kind bridge by docker (deduced)\n"
    "4 - veth1a2b      UP      7a:1c:00:00:00:02 ethernet  <BROADCAST, "
    "MULTICAST> master docker0 kind veth by docker (deduced)\n"
    "5 - wg0           UNKNOWN MACLESS           none      <> kind wireguard\n"
    "6 - eth9          DOWN    52:54:00:00:00:09 ethernet  <BROADCAST, "
    "MULTICAST> master br0\n";

static const char addrs[] = "enp8s0:\n"
                            "\t10.79.0.100/24 global dynamic\n"
                            "docker0:\n"
                            "\t172.17.0.1/16 global\n"
                            "wg0:\n"
                            "\t10.66.0.2/32 global\n"
                            "\t\t[no broadcast]  valid_lifetime forever\n";

static const char routes[] = "enp8s0:\n"
                             "\t[100]   default via 10.79.0.1\n"
                             "docker0:\n"
                             "\t[-]     172.17.0.0/16\n"
                             "wg0:\n"
                             "\t[-]     10.66.0.0/24\n"
                             "\t[-]     10.67.0.0/24\n";

static const char tables[] = "main:\n"
                             "\twg0:\n"
                             "\t\t[-]     10.66.0.0/24\n"
                             "local:\n"
                             "\tdocker0:\n"
                             "\t\t[0]     local 172.17.0.1\n";

int main(void) {
	struct m_virt v[VIRT_MAX];
	int n = ipout_links(links, v, VIRT_MAX);
	CHECK(n == 3, "only the virtual ones, without lo nor the plain ones");
	CHECK(!strcmp(v[0].name, "docker0") && !strcmp(v[0].kind, "bridge") &&
	          !strcmp(v[0].by, "docker") && !v[0].master[0],
	      "a bridge with its kind and who made it");
	CHECK(!strcmp(v[1].name, "veth1a2b") && !strcmp(v[1].master, "docker0") &&
	          !strcmp(v[1].kind, "veth"),
	      "a veth joined to its bridge");
	CHECK(!strcmp(v[2].name, "wg0") && !strcmp(v[2].mac, "MACLESS") &&
	          !v[2].by[0] && !strcmp(v[2].state, "UNKNOWN"),
	      "a tunnel without mac nor a guessed maker");
	CHECK(ipout_links(links, v, 1) == 1, "the room is respected");

	n = ipout_links(links, v, VIRT_MAX);
	ipout_addrs(addrs, v, n);
	CHECK(v[0].naddr == 1 && !strcmp(v[0].addr[0], "172.17.0.1/16"),
	      "the address of the bridge");
	CHECK(v[1].naddr == 0, "the veth has none");
	CHECK(v[2].naddr == 1 && !strcmp(v[2].addr[0], "10.66.0.2/32"),
	      "verbose lines are no addresses");

	ipout_routes(routes, v, n);
	CHECK(v[0].nroute == 1 && !strcmp(v[0].route[0], "172.17.0.0/16"),
	      "a route without its metric");
	CHECK(v[2].nroute == 2 && !strcmp(v[2].route[1], "10.67.0.0/24"),
	      "every route of the tunnel");

	n = ipout_links(links, v, VIRT_MAX);
	ipout_routes(tables, v, n);
	CHECK(v[2].nroute == 1 && !strcmp(v[2].route[0], "10.66.0.0/24"),
	      "routes under a table heading");
	CHECK(v[0].nroute == 1 && !strcmp(v[0].route[0], "local 172.17.0.1"),
	      "and in other tables");

	n = ipout_links("", v, VIRT_MAX);
	CHECK(n == 0, "nothing gives nothing");
	return test_summary();
}
