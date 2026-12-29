#!/bin/sh
fail=0
dir=$(mktemp -d)
trap 'kill $pid 2>/dev/null; rm -rf "$dir"' EXIT

check() {
	if [ "$1" = "$2" ]; then
		echo "ok - $3"
	else
		echo "not ok - $3 (got '$1', want '$2')"
		fail=1
	fi
}

sock=$dir/netd.sock
build/test/tools/fake-netd "$sock" tests/data/netd-icewall "$dir/log" &
pid=$!
for i in 1 2 3 4 5 6 7 8 9 10; do
	[ -S "$sock" ] && break
	sleep 0.1
done

export FAKE_SUDO_LOG="$dir/sudo"
il() {
	ICELINK_NETD=$sock ICELINK_SUDO=$PWD/tests/tools/fake-sudo.sh \
		build/test/icelink "$@" 2>"$dir/err"
}
tui() {
	printf '%s\n' "$@" | ICELINK_NETD=$sock ICELINK_HEADLESS=100x24 \
		ICELINK_IP=$PWD/tests/tools/fake-ip.sh \
		ICELINK_SUDO=$PWD/tests/tools/fake-sudo.sh build/test/icelink
}
unset SUDO_ASKPASS
sent() { grep -c "^$1\$" "$dir/log"; }

check "$(il rules)" "$(sed -n '/^> RULES$/,/^OK$/p' tests/data/netd-icewall |
	sed '1d;$d')" "rules gives the list as icewall does"
check "$(il rule add in allow protocol tcp port 22 profile 100-casa)" \
	"added 10 allow direction in interface - protocol tcp port 22 from - to - profile 100-casa active yes" \
	"rule add prints the rule it made"
: >"$dir/sudo"
il rule add in allow protocol tcp port 22
check "$?:$(cat "$dir/sudo"):$(cat "$dir/err")" \
	"0:rule add in allow protocol tcp port 22:" \
	"what needs root goes through sudo"
il rule add in deny port x
check "$?:$(cat "$dir/err")" "1:icelink: key port invalid port: x" \
	"a refused key says which"
check "$(il rule set 7 in deny protocol tcp port 8080 profile 500-casa)" \
	"added 7 deny direction in interface - protocol tcp port 8080 from - to - profile 500-casa active no" \
	"rule set prints the rule"
il rule delete 8
check "$?:$(sent 'RULE-DELETE 8')" "0:1" "rule delete"
il rule order 7 up
check "$?:$(sent 'RULE-ORDER 7 up')" "0:1" "rule order"
il rule order 7 sideways
check "$?" "2" "a place is a number, up or down"
il rule add across allow
check "$?" "2" "a direction is in or out"
il out deny
check "$?:$(sent 'OUT deny')" "0:1" "out deny needs no root"
: >"$dir/sudo"
il out allow
check "$?:$(cat "$dir/sudo")" "0:out allow" "out allow does"
il onion close sshd
check "$?:$(sent 'ONION close sshd')" "0:1" "onion close"
: >"$dir/sudo"
FAKE_SUDO_RC=1 il onion open sshd
check "$?:$(cat "$dir/sudo")" "1:onion open sshd" \
	"without root, onion open fails as sudo does"

screen=$(tui wait 'keys 4' wait show)
check "$(printf '%s\n' "$screen" | grep -c 'onion  *sshd  22  →  127.0.0.1:22')" 1 \
	"the section lists the services in the input"
tui wait 'keys 4' wait 'keys %20' wait >/dev/null
check "$(sent 'ONION close sshd')" 2 "Space closes one"
: >"$dir/sudo"
screen=$(tui wait 'keys 4' wait 'keys ljj%20' wait show)
check "$(cat "$dir/sudo"):$(printf '%s\n' "$screen" | grep -c 'run icelink out allow in a terminal')" \
	":1" "without SUDO_ASKPASS it says what to run"
export SUDO_ASKPASS=/bin/true
tui wait 'keys 4' wait 'keys ljj%20' wait >/dev/null
check "$(cat "$dir/sudo")" "askpass
out allow" "with it, the output opens through sudo -A"
exit $fail
