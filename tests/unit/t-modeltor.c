#include "model.c"
#include "modelrule.c"
#include "modeltor.c"
#include "proto.c"
#include "test.h"

static struct model m;

static int feed(enum req r, const char *const *lines) {
	int changed = 0;
	model_sent(&m, r);
	for (int i = 0; lines[i]; i++)
		changed |= model_line(&m, lines[i]);
	return changed;
}

static int line(const char *s) { return model_line(&m, s); }

int main(void) {
	model_init(&m);
	m.online = 1;
	int c = feed(REQ_TOR, (const char *const[]){
	                          "tor starting progress 45 iface wlp3s0 bridge "
	                          "snowflake from switch",
	                          "OK", NULL});
	CHECK((c & MODEL_TOR) && !strcmp(m.t.tor.state, "starting") &&
	          m.t.tor.progress == 45 && !strcmp(m.t.tor.iface, "wlp3s0") &&
	          !strcmp(m.t.tor.bridge, "snowflake") &&
	          !strcmp(m.t.tor.from, "switch"),
	      "the tor line");
	CHECK(!strcmp(m.t.tor.guards, "-"), "no guards when they are not said");
	c = line("event tor on progress 100 iface wlp3s0 bridge - from profile "
	         "guards 2871/3186");
	CHECK((c & MODEL_TOR) && !strcmp(m.t.tor.state, "on") &&
	          m.t.tor.progress == 100 && !strcmp(m.t.tor.from, "profile") &&
	          !strcmp(m.t.tor.guards, "2871/3186"),
	      "event tor changes it");
	line("event tor off progress 900 iface - bridge - from -");
	CHECK(!strcmp(m.t.tor.state, "off") && m.t.tor.progress == 0,
	      "a progress out of range is 0");

	c = feed(REQ_CIRCUITS,
	         (const char *const[]){
	             "circuit 7 BUILT purpose GENERAL path "
	             "$AAAA,$BBBB,$CCCC names alpha,beta,gamma countries de,nl,?? "
	             "program git target github.com%3A443 pq yes",
	             "circuit 8 BUILT purpose GENERAL path $DDDD,$EEEE,$FFFF names "
	             "d,e,f countries fr,se,us program ev%5Cx1Bil program-marks "
	             "control target a.b target-marks mixed,confusable pq no",
	             "circuit 9 CLOSED purpose GENERAL path - names - countries - "
	             "program - target - pq no",
	             "OK", NULL});
	const struct m_circ *k = model_circuit(&m, "7");
	CHECK((c & MODEL_CIRCUITS) && m.t.ncirc == 2 && k && k->nhop == 3 &&
	          !strcmp(k->hop[2].cc, "??") && !strcmp(k->hop[1].name, "beta") &&
	          !strcmp(k->hop[0].fp, "$AAAA") && k->pq &&
	          !strcmp(k->target, "github.com%3A443"),
	      "the circuits with their hops; a closed one is not kept");
	const struct m_circ *e = model_circuit(&m, "8");
	CHECK(!strcmp(e->program_marks, "control") &&
	          !strcmp(e->target_marks, "mixed,confusable") &&
	          !strcmp(k->program_marks, "-"),
	      "each text with its marks");
	line("event circuit 10 EXTENDED purpose HS_CLIENT_REND path $1,$2 names "
	     "a,b countries ch,at program - target - pq no");
	CHECK(m.t.ncirc == 3 && model_circuit(&m, "10")->nhop == 2,
	      "a new one by its event");
	c = line("event circuit 7 CLOSED purpose GENERAL path - names - "
	         "countries - program - target - pq no");
	CHECK((c & MODEL_CIRCUITS) && m.t.ncirc == 2 && !model_circuit(&m, "7"),
	      "a closed one goes");

	c = feed(REQ_MOAT, (const char *const[]){"OK", NULL});
	CHECK((c & MODEL_MOAT) && m.t.moat.state == MOAT_ASKING, "moat asked");
	c = line("event moat captcha");
	CHECK((c & MODEL_MOAT) && m.t.moat.state == MOAT_CAPTCHA,
	      "the captcha is ready");
	c = feed(REQ_CAPTCHA,
	         (const char *const[]){"captcha 1/2 QUJD", "captcha 2/2 REVG", "OK",
	                               NULL});
	CHECK((c & MODEL_CAPTCHA) && m.t.cap.done && m.t.cap.got == 2 &&
	          m.t.cap.len[1] == 4 &&
	          !memcmp(m.t.cap.b64 + TOR_CHUNK, "REVG", 4),
	      "its pieces, in order");
	int serial = m.t.cap.serial;
	feed(REQ_CAPTCHA, (const char *const[]){"captcha 1/2 QUJD",
	                                        "captcha 3/2 REVG", "OK", NULL});
	CHECK(!m.t.cap.done && m.t.cap.serial == serial,
	      "a piece out of order spoils it");
	feed(REQ_CAPTCHA,
	     (const char *const[]){"captcha 1/2 QUJD", "captcha 2/2 REVG",
	                           "captcha 3/2 R0hJ", NULL});
	CHECK(m.t.cap.got == -1, "a piece past its total spoils it");
	line("OK");
	CHECK(!m.t.cap.done && m.t.cap.got == 0 && m.t.cap.serial == serial,
	      "and nothing is shown");
	static char many[TOR_CHUNKS + 1][TOR_WORD];
	static const char *lines[TOR_CHUNKS + 2];
	for (int i = 0; i <= TOR_CHUNKS; i++) {
		snprintf(many[i], sizeof(many[i]), "captcha %d/%d QUJD", i + 1,
		         TOR_CHUNKS);
		lines[i] = many[i];
	}
	feed(REQ_CAPTCHA, lines);
	CHECK(m.t.cap.got == -1, "so do more pieces than it can hold");
	line("OK");
	CHECK(!m.t.cap.done && m.t.cap.serial == serial, "and none is shown");
	feed(REQ_CAPTCHA, (const char *const[]){"captcha 1/1 QU;D", "OK", NULL});
	CHECK(!m.t.cap.done, "and one that is not base64");
	feed(REQ_SOLVE, (const char *const[]){"OK", NULL});
	CHECK(m.t.moat.state == MOAT_SOLVING, "the answer goes");
	line("event moat wrong");
	CHECK(m.t.moat.wrong && m.t.moat.state == MOAT_SOLVING, "a wrong one");
	line("event moat captcha");
	CHECK(m.t.moat.wrong && m.t.moat.state == MOAT_CAPTCHA,
	      "then another captcha, still saying it");
	line("event moat bridges 500-cafe 3");
	CHECK(m.t.moat.state == MOAT_DONE && m.t.moat.bridges == 3 &&
	          !strcmp(m.t.moat.profile, "500-cafe") && !m.t.moat.wrong,
	      "the bridges, in that profile");
	line("event moat failed moat said no");
	CHECK(m.t.moat.state == MOAT_FAILED &&
	          !strcmp(m.t.moat.reason, "moat said no"),
	      "a failure with its reason");
	return test_summary();
}
