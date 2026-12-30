#include "model.c"
#include "modelrule.c"
#include "modeltor.c"
#include "proto.c"
#include "test.h"

static const char *const alert7 =
    "ALERT 7 casa alert 111/8 stop by tundra-blueice-arp on enp8s0 ts "
    "1762171512.347 reply force,disconnect info case D -- gateway changed";

int main(void) {
	static struct model m;
	model_init(&m);
	model_sent(&m, REQ_STATUS);
	CHECK(model_line(&m, "iface enp8s0 state connected profile casa address "
	                     "10.79.0.100/24 ssid - bssid -") == 0 &&
	          m.nif == 0,
	      "a list is staged until its OK");
	CHECK(model_line(&m, "OK") == MODEL_IFACES_CHANGED && m.nif == 1 &&
	          !strcmp(m.ifs[0].name, "enp8s0") &&
	          !strcmp(m.ifs[0].state, "connected") &&
	          !strcmp(m.ifs[0].address, "10.79.0.100/24") && !m.npending,
	      "OK takes the list");

	model_sent(&m, REQ_STATUS);
	model_line(&m,
	           "iface wlp3s0 state idle profile - address - ssid - bssid -");
	CHECK(model_line(&m, alert7) == MODEL_ALERTS_CHANGED && m.nal == 1 &&
	          m.al[0].id == 7 && m.al[0].level == 8 &&
	          !strcmp(m.al[0].profile, "casa") &&
	          !strcmp(m.al[0].iface, "enp8s0"),
	      "an alert in the middle of a list");
	model_line(&m, "OK");
	CHECK(m.nif == 1 && !strcmp(m.ifs[0].name, "wlp3s0"),
	      "a new list replaces the old one");
	CHECK(model_alerted(&m, "enp8s0", NULL) &&
	          model_alerted(&m, NULL, "casa") &&
	          !model_alerted(&m, "wlp3s0", NULL),
	      "what an alert marks");
	model_line(&m, alert7);
	CHECK(m.nal == 1, "the same alert twice is one");
	CHECK(model_line(&m, "event alert-closed 7 force") ==
	              MODEL_ALERTS_CHANGED &&
	          m.nal == 0,
	      "alert-closed drops it");
	CHECK(model_line(&m, "event alert-closed 9 force") == 0,
	      "an unknown alert closed changes nothing");
	CHECK(model_line(&m, "ALERT x casa alert 111/8 stop by a on b") == 0 &&
	          model_line(&m, "ALERT 8 casa nonsense") == 0 && m.nal == 0,
	      "broken alerts are dropped");

	CHECK(model_line(&m, "event connected enp8s0 casa address 10.0.0.2/24") ==
	          MODEL_STATUS_STALE,
	      "a connection makes the status stale");
	CHECK(model_line(&m, "event disconnected enp8s0 casa") ==
	          MODEL_STATUS_STALE,
	      "and a disconnection");

	model_sent(&m, REQ_STATUS);
	model_line(&m, "iface eth0 state connected profile - address - trusted "
	               "no override - alert - ssid - bssid - radio - kind cable "
	               "signal - bars 9 up - lease 30 scanning no dns - gateway "
	               "10.0.0.1");
	model_line(&m, "OK");
	const struct m_iface *e = model_iface(&m, "eth0");
	CHECK(e && e->bars == 4 && e->up == -1 && e->lease == 30 && !e->signal &&
	          !e->scanning && !strcmp(e->dns, "-") &&
	          !strcmp(e->gateway, "10.0.0.1") && !strcmp(e->ssid_safe, "-") &&
	          !strcmp(e->mac_device, "-") && !strcmp(e->base_mac_device, "-"),
	      "the fields of the state, - when there is none");
	CHECK(model_line(&m, "event state eth0 configuring") ==
	              MODEL_STATUS_STALE &&
	          !strcmp(e->state, "configuring"),
	      "a state event changes it and asks the rest");

	model_sent(&m, REQ_STATUS);
	model_line(&m, "iface wlp3s0 state connected profile cafe address - "
	               "trusted no override - alert - ssid - bssid - radio on "
	               "kind wifi mac 3c:22:fb:01:02:03 mac-kind random mac-vendor "
	               "apple base-tor - base-mac random base-mac-vendor private "
	               "ssid-safe - ssid-marks - mac-device phone base-mac-device "
	               "watch");
	model_line(&m, "OK");
	e = model_iface(&m, "wlp3s0");
	CHECK(e && !strcmp(e->mac_vendor, "apple") &&
	          !strcmp(e->mac_device, "phone") &&
	          !strcmp(e->base_mac_vendor, "private") &&
	          !strcmp(e->base_mac_device, "watch") &&
	          !strcmp(e->ssid_marks, "-"),
	      "the class of the mac and of its base, at the end of the line");

	model_sent(&m, REQ_VENDORS);
	model_line(&m, "vendor samsung devices laptop,phone,tablet,watch,tv "
	               "prefixes 901");
	model_line(&m, "vendor garmin devices watch prefixes 15");
	model_line(&m, "vendor apple devices laptop,phone,tablet,watch,tv,speaker "
	               "prefixes 1553");
	CHECK(m.nvendor == 0, "the vendors are staged until their OK");
	CHECK(model_line(&m, "OK") == MODEL_VENDORS_CHANGED && m.nvendor == 3 &&
	          !strcmp(m.vendors[0].name, "apple") &&
	          !strcmp(m.vendors[1].name, "garmin") &&
	          !strcmp(m.vendors[2].name, "samsung") &&
	          m.vendors[0].prefixes == 1553 &&
	          !strcmp(m.vendors[1].devices, "watch"),
	      "OK takes them, by name");
	const struct m_vendor *g = model_vendor(&m, "garmin");
	CHECK(g && model_vendor_makes(g, "watch") &&
	          !model_vendor_makes(g, "printer") &&
	          !model_vendor_makes(g, "wat") &&
	          model_vendor_makes(model_vendor(&m, "apple"), "speaker") &&
	          !model_vendor(&m, "nokia"),
	      "who makes what");
	model_sent(&m, REQ_VENDORS);
	CHECK(model_line(&m, "ERROR unknown command") == MODEL_FAILED &&
	          m.nvendor == 3,
	      "a refusal keeps the ones it had");

	model_sent(&m, REQ_PROFILES);
	model_line(&m, "profile cafe interface wlp3s0 autoconnect yes trusted no "
	               "ssid cafe security wpa2 mac random tor on mac-device "
	               "phone mac-vendor apple");
	model_line(&m, "profile casa interface enp8s0 autoconnect yes trusted yes "
	               "ssid - security - mac - tor -");
	model_line(&m, "OK");
	CHECK(m.nprof == 2 && !strcmp(m.profs[0].mac_device, "phone") &&
	          !strcmp(m.profs[0].mac_vendor, "apple") &&
	          !strcmp(m.profs[1].mac_device, "-") &&
	          !strcmp(m.profs[1].mac_vendor, "-"),
	      "a profile says its class and vendor, if it has them");

	model_sent(&m, REQ_OTHER);
	CHECK(model_line(&m, "ERROR unknown profile") == MODEL_FAILED &&
	          !strcmp(m.error, "unknown profile") && !m.npending,
	      "an error is kept and answers its request");
	CHECK(model_line(&m, "OK") == 0, "an OK nobody waits for");

	model_line(&m, alert7);
	model_sent(&m, REQ_STATUS);
	model_offline(&m);
	CHECK(!m.nal && !m.npending && !m.online,
	      "offline forgets alerts and requests");
	return test_summary();
}
