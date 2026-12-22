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
	          !strcmp(e->gateway, "10.0.0.1") && !strcmp(e->ssid_safe, "-"),
	      "the fields of the state, - when there is none");
	CHECK(model_line(&m, "event state eth0 configuring") ==
	              MODEL_STATUS_STALE &&
	          !strcmp(e->state, "configuring"),
	      "a state event changes it and asks the rest");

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
