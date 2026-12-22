#include "ipout.c"
#include "model.c"
#include "modelrule.c"
#include "modeltor.c"
#include "netmap.c"
#include "proto.c"
#include "test.h"
#include "text.c"
#include "width.c"

#include "net-fixture.h"

static struct model m;
static struct netmap map;
static char more[MODEL_IFACES][MODEL_NAME];

static void build(int nmore) {
	struct netmap_in in = {&m, NULL, 0, 0, more, nmore, NULL, 0};
	netmap_build(&in, &map);
}

static const struct node *at(const char *key) {
	int i = netmap_find(&map, key);
	return i < 0 ? NULL : &map.n[i];
}

int main(void) {
	model_init(&m);
	m.online = 1;
	fx_feed(&m, REQ_ALERTS, fx_alerts);
	fx_feed(&m, REQ_STATUS, fx_status);
	fx_feed(&m, REQ_NETWORKS, fx_networks);
	CHECK(m.nnet == 9 && m.nscan == 1 && m.scans[0].age == 12,
	      "the list and its age are kept");
	build(0);

	const struct node *e = at("i:enp8s0"), *c = at("n:enp8s0"),
	                  *w = at("w:enp8s0");
	CHECK(e && c && w && e->row == c->row && c->row == w->row,
	      "the cable branch is one row: interface, network, internet");
	CHECK(e && !strcmp(e->info, "cable"), "the interface says cable");
	CHECK(c && !strcmp(c->label, "100-casa") && c->alert,
	      "a cable network is its profile, with the alert");
	const struct node *wi = at("i:wlp3s0"), *wn = at("n:wlp3s0"),
	                  *ww = at("w:wlp3s0");
	CHECK(wi && wn && ww && wn->x == c->x && ww->x == w->x,
	      "the columns line up between branches");
	CHECK(wn && !strcmp(wn->label, "cafe") && !wn->alert,
	      "the wifi network is its name");
	CHECK(wn && !strcmp(wn->info, netmap_bars(-48)), "with its bars");

	int idx[MODEL_NETS];
	int nf = netmap_found(&m, 1, idx, MODEL_NETS);
	CHECK(nf == 7, "the active one and the repeated name are left out");
	CHECK(nf == 7 && !strcmp(m.nets[idx[0]].ssid, "Casa%20Ana"),
	      "those with a profile go first");
	CHECK(nf == 7 && !strcmp(m.nets[idx[1]].ssid, "Libre") &&
	          m.nets[idx[1]].signal == -52,
	      "then by signal, the strongest of a name");
	CHECK(nf == 7 && !strcmp(m.nets[idx[6]].ssid, "Old"), "the weakest last");

	int found = 0, mores = 0;
	const struct node *last = NULL, *mo = NULL;
	for (int i = 0; i < map.nn; i++) {
		found += map.n[i].kind == NODE_FOUND;
		if (map.n[i].kind == NODE_FOUND)
			last = &map.n[i];
		if (map.n[i].kind == NODE_MORE) {
			mores++;
			mo = &map.n[i];
		}
	}
	CHECK(found == 6 && mores == 1, "six are shown and one node for the rest");
	CHECK(mo && !strcmp(mo->label, "+1 more") && mo->last,
	      "the rest says how many");
	CHECK(last && !last->last, "the sixth is not the end of the tree");
	CHECK(at("f:wlp3s0:Hotel%20Sol") &&
	          !strcmp(at("f:wlp3s0:Hotel%20Sol")->label, "Hotel Sol"),
	      "a name is decoded");
	CHECK(at("f:wlp3s0:02:00:00:00:07:00") &&
	          !strcmp(at("f:wlp3s0:02:00:00:00:07:00")->label, "hidden"),
	      "a hidden one has no name");
	const struct node *f0 = at("f:wlp3s0:Casa%20Ana");
	CHECK(f0 && wn && f0->row == wn->row + 1 && f0->x == wn->x + 2,
	      "found networks hang under the active one");

	snprintf(more[0], sizeof(more[0]), "wlp3s0");
	build(1);
	found = mores = 0;
	for (int i = 0; i < map.nn; i++) {
		found += map.n[i].kind == NODE_FOUND;
		mores += map.n[i].kind == NODE_MORE;
	}
	CHECK(found == 7 && mores == 0, "opened, every one is shown");
	CHECK(at("f:wlp3s0:Old") && at("f:wlp3s0:Old")->last,
	      "and the last closes the tree");

	CHECK(netmap_near(&map, wi->row, 1000) == netmap_find(&map, "w:wlp3s0"),
	      "the nearest on a row");
	CHECK(netmap_near(&map, 99, 0) < 0, "no row, no node");

	char out[64];
	netmap_name("a%0Ab%5Cc", out, sizeof(out));
	CHECK(!strcmp(out, "a\\x0Ab\\\\c"), "a control byte is shown escaped");
	CHECK(!strcmp(netmap_bars(-90), "\xe2\x96\x82"), "one bar when weak");
	CHECK(!strcmp(netmap_bars(-40),
	              "\xe2\x96\x82\xe2\x96\x84\xe2\x96\x86\xe2\x96\x88"),
	      "four when strong");

	model_init(&m);
	build(0);
	CHECK(map.nn == 0, "nothing known, no map");
	m.online = 1;
	fx_feed(&m, REQ_STATUS, fx_status);
	fx_feed(&m, REQ_NETWORKS, fx_networks);
	model_line(&m, "event tor starting progress 40 iface wlp3s0 bridge - from "
	               "switch");
	build(0);
	const struct node *t = at("t:wlp3s0"), *tw = at("w:wlp3s0"),
	                  *cw = at("w:enp8s0");
	CHECK(t && tw && cw && t->row == tw->row && t->x < tw->x &&
	          tw->x == cw->x && !strcmp(t->info, "40%") &&
	          !strcmp(tw->info, "by tor") && !strcmp(cw->info, "direct") &&
	          !at("t:enp8s0"),
	      "Tor goes before internet on its branch, internet still lined up");
	model_line(&m, "event tor off progress 0 iface - bridge - from -");
	build(0);
	CHECK(!at("t:wlp3s0") && !strcmp(at("w:wlp3s0")->info, "direct"),
	      "off, it goes");
	return test_summary();
}
