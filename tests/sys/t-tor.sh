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
build/test/tools/fake-netd "$sock" tests/data/netd-tor "$dir/log" &
pid=$!
for i in 1 2 3 4 5 6 7 8 9 10; do
	[ -S "$sock" ] && break
	sleep 0.1
done

il() {
	ICELINK_NETD=$sock build/test/icelink "$@" 2>"$dir/err"
}
tui() {
	printf '%s\n' "$@" | ICELINK_NETD=$sock ICELINK_HEADLESS=${size:-100x24} \
		ICELINK_SHARE=$PWD/build/share \
		ICELINK_IP=$PWD/tests/tools/fake-ip.sh build/test/icelink
}
sent() { grep -c "^$1\$" "$dir/log"; }

check "$(il tor)" "tor starting 45 wlp3s0 snowflake switch 2871/3186" "tor gives its state"
il tor on
check "$?:$(sent 'TOR wlp3s0 on')" "0:1" "tor on takes the connection there is"
il tor on obfs4
check "$?:$(sent 'TOR wlp3s0 on obfs4')" "0:1" "with a bridge"
il tor off wlp3s0
check "$?:$(sent 'TOR wlp3s0 off')" "0:1" "tor off on an interface"
il tor profile
check "$?:$(sent 'TOR wlp3s0 profile')" "0:1" "tor profile goes back to it"
il tor on enp8s0
check "$?:$(cat "$dir/err")" "1:icelink: no connection on the interface" \
	"a refusal exits 1"
il tor on wlp3s0 obfs4 x
check $? 2 "three arguments are too many"
check "$(il tor circuits)" "circuit 7 BUILT GENERAL pq de,nl,?? alpha,beta,gamma \$AAAA,\$BBBB,\$CCCC - - git github.com%3A443
circuit 8 BUILT GENERAL - fr,se,us d,e,f \$DDDD,\$EEEE,\$FFFF - mixed curl example.org%3A80" \
	"tor circuits, one line each"
check "$(il tor circuits GitHub | cut -d' ' -f2)" "7" \
	"filtered by program or target"
il tor newnym
check "$?:$(cat "$dir/err")" "1:icelink: new identity in 7 s" \
	"a new identity too soon says when"

: >"$dir/log"
out=$(printf 'bad\nabc\n' | TERM=frost il bridges)
check "$?:$(printf '%s\n' "$out" | grep -c 'bridges 500-cafe 2$')" "0:1" \
	"bridges asks again after a wrong answer"
check "$(sent TOR-MOAT-CAPTCHA):$(sent 'TOR-MOAT obfs4')" "2:1" \
	"one captcha each time"
check "$(printf '%s\n' "$out" | grep -c 'frost image [0-9]* data QUJD')" 2 \
	"the captcha goes to frost"
TERM=xterm il bridges
check "$?:$(cat "$dir/err")" "1:icelink: the captcha of the bridges needs frost" \
	"out of frost it says so"
TERM=frost il bridges nope </dev/null
check "$?:$(cat "$dir/err")" "1:icelink: no profile nope" "a profile that is not"
TERM=frost il bridges 500-cafe webtunnel </dev/null
check "$?:$(cat "$dir/err")" "1:icelink: moat busy" "a refusal of moat"
TERM=frost il bridges obfs4 500-cafe
check $? 2 "the profile goes first"
mkfifo "$dir/in"
TERM=frost ICELINK_NETD=$sock build/test/icelink bridges <"$dir/in" >/dev/null 2>&1 &
p2=$!
exec 3>"$dir/in"
for i in 1 2 3 4 5 6 7 8 9 10; do
	[ "$(sent TOR-MOAT-CAPTCHA)" -ge 3 ] && break
	sleep 0.1
done
sleep 0.2
kill -INT $p2
wait $p2
check "$?:$(sent TOR-MOAT-CANCEL)" "1:1" "Ctrl+C cancels moat"
exec 3>&-

: >"$dir/log"
screen=$(tui wait 'keys 1' wait show)
check "$(printf '%s\n' "$screen" | grep -c '^    wlp3s0 wifi \(─\)* cafe \(─\)* Tor 45% \(─\)* internet by tor')" 1 \
	"Network shows Tor on its branch"
tui wait 'keys 1' wait 'keys jl' 'keys t' wait >/dev/null
check "$(sent 'TOR wlp3s0 off')" 1 "t takes it off"

screen=$(tui wait 'keys 3' wait show)
check "$(printf '%s\n' "$screen" | grep -c ' 7 *BUILT *de alpha ─ nl beta ─ ?? gamma *git → github.com:443')" 1 \
	"Tor shows its circuits"
screen=$(size=150x42 tui wait 'keys 3' wait show)
check "$(printf '%s\n' "$screen" | grep -c '^at 37 6 frost layer 26 below; draw 3 0.00 0.00 57.00 12.00$')" 1 \
	"wide, over the installed map"
: >"$dir/log"
screen=$(tui wait 'keys 3' wait 'keys n' wait show)
check "$(sent TOR-IDENTITY):$(printf '%s\n' "$screen" | grep -c '^ new identity in 7 s')" "1:1" \
	"n asks a new identity"
screen=$(tui wait 'keys 3' wait 'keys b' 'keys %0D' 'keys %0D' wait wait \
	'keys abc%0D' wait wait show)
check "$(sent 'TOR-MOAT-SOLVE 500-cafe abc'):$(printf '%s\n' "$screen" | grep -c '^ 2 bridges saved in 500-cafe')" "1:1" \
	"b asks bridges through the captcha"
exit $fail
