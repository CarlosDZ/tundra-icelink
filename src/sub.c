#include "sub.h"

#include <stdio.h>
#include <string.h>

#include "call.h"
#include "subnet.h"
#include "subprof.h"
#include "subrule.h"
#include "subtor.h"

void sub_status_format(const struct model *m, struct buf *out) {
	for (int i = 0; i < m->nif; i++) {
		const struct m_iface *f = &m->ifs[i];
		char line[6 * MODEL_SSID];
		snprintf(line, sizeof(line), "%s %s %s %s %s %s\n", f->name, f->state,
		         f->profile, f->address,
		         model_alerted(m, f->name, NULL) ? "alert" : "-", f->ssid);
		buf_adds(out, line);
	}
}

static int sub_status(const struct run_env *env, char **args, int n) {
	(void)args;
	(void)n;
	static struct call c;
	struct buf out = {0};
	if (call_open(&c, env->netd) < 0)
		return 1;
	int rc = call_send(&c, REQ_ALERTS, "ALERTS") < 0 ||
	                 call_send(&c, REQ_STATUS, "STATUS") < 0 ||
	                 call_wait(&c) < 0
	             ? 1
	             : 0;
	if (!rc) {
		sub_status_format(&c.m, &out);
		if (out.oom)
			rc = 1;
		else if (out.n)
			fwrite(out.s, 1, out.n, stdout);
	}
	buf_free(&out);
	call_close(&c);
	return rc;
}

const struct sub subs[] = {
    {"status", "", 0, 0, 0, sub_status},
    {"networks", "[interface]", 0, 1, 0, subnet_networks},
    {"scan", "[interface]", 0, 1, 0, subnet_scan},
    {"connect", "<name> [interface]", 1, 2, 0, subnet_connect},
    {"disconnect", "<interface>", 1, 1, 0, subnet_disconnect},
    {"wifi", "on|off", 1, 1, 0, subnet_wifi},
    {"virtual", "", 0, 0, 0, subnet_virtual},
    {"profiles", "", 0, 0, 0, subprof_profiles},
    {"profile show", "<profile>", 1, 1, 0, subprof_show},
    {"profile keys", "", 0, 0, 0, subprof_keys},
    {"profile new", "<key> <value>...", 2, 30, 0, subprof_new},
    {"profile set", "<profile> <key> <value>...", 3, 29, 0, subprof_set},
    {"profile rename", "<profile> <text>", 2, 2, 0, subprof_rename},
    {"profile order", "<profile> <number>|up|down", 2, 2, 0, subprof_order},
    {"profile delete", "<profile>", 1, 1, 0, subprof_delete},
    {"profile fingerprint", "<profile>", 1, 1, 0, subprof_fingerprint},
    {"base", "[interface]", 0, 1, 0, subprof_base},
    {"base set", "<interface> [<key> <value>]...", 1, 29, ROOT_ALWAYS,
     subprof_base_set},
    {"tor", "", 0, 0, 0, subtor_status},
    {"tor on", "[interface] [obfs4|snowflake|meek|file|none]", 0, 2, 0,
     subtor_on},
    {"tor off", "[interface]", 0, 1, 0, subtor_off},
    {"tor profile", "[interface]", 0, 1, 0, subtor_profile},
    {"tor circuits", "[text]", 0, 1, 0, subtor_circuits},
    {"tor newnym", "", 0, 0, 0, subtor_newnym},
    {"bridges", "[profile] [obfs4|webtunnel]", 0, 2, 0, subtor_bridges},
    {"rules", "", 0, 0, 0, subrule_rules},
    {"rule add", "in|out allow|deny [<key> <value>]...", 2,
     2 + 2 * SUBRULE_KEYS, ROOT_ASKED, subrule_add},
    {"rule set", "<id> in|out allow|deny [<key> <value>]...", 3,
     3 + 2 * SUBRULE_KEYS, ROOT_ASKED, subrule_set},
    {"rule delete", "<id>", 1, 1, 0, subrule_delete},
    {"rule order", "<id> <place>|up|down", 2, 2, 0, subrule_order},
    {"onion", "close|open <service>", 2, 2, ROOT_ASKED, subrule_onion},
    {"out", "allow|deny|file", 1, 1, ROOT_ASKED, subrule_out},
};

const int nsubs = (int)(sizeof(subs) / sizeof(subs[0]));

static int sub_words(const char *name, int argc, char *const argv[]) {
	int n = 0;
	for (const char *p = name; *p; n++) {
		size_t len = strcspn(p, " ");
		if (n >= argc || strlen(argv[n]) != len || strncmp(argv[n], p, len))
			return 0;
		p += len;
		p += *p == ' ';
	}
	return n;
}

int sub_match(int argc, char *const argv[], int *used) {
	int best = -1;
	*used = 0;
	for (int i = 0; i < nsubs; i++) {
		int n = sub_words(subs[i].name, argc, argv);
		if (n > *used) {
			best = i;
			*used = n;
		}
	}
	return best;
}

void sub_usage(FILE *f, const char *lead) {
	for (int i = 0; i < nsubs; i++)
		fprintf(f, "%s%s%s%s\n", lead, subs[i].name, *subs[i].args ? " " : "",
		        subs[i].args);
}
