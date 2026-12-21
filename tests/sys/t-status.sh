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

icelink=build/test/icelink
sock=$dir/netd.sock
ICELINK_NETD=$sock $icelink status 2>"$dir/err"
check $? 1 "status without tundra-networkd exits 1"
check "$(cat "$dir/err")" "icelink: tundra-networkd does not answer" \
	"and says so"

build/test/tools/fake-netd "$sock" tests/data/netd-basic "$dir/log" &
pid=$!
for i in 1 2 3 4 5 6 7 8 9 10; do
	[ -S "$sock" ] && break
	sleep 0.1
done

status=$(ICELINK_NETD=$sock $icelink status)
check $? 0 "status exits 0"
check "$status" "enp8s0 connected casa 10.79.0.100/24 alert -
wlp3s0 connected cafe 10.80.0.119/24 - caf%C3%A9" "status lists the interfaces"

tui=$(printf 'wait\nmodel\nshow\n' |
	ICELINK_NETD=$sock ICELINK_HEADLESS=80x24 $icelink)
check "$(printf '%s\n' "$tui" | sed -n '1,/^--$/p' | sed '$d')" "$status" \
	"the interface sees what status sees"
check "$(printf '%s\n' "$tui" | grep -c 'Network !.*Profiles !')" 1 \
	"the alert marks the menu"

check "$(grep -c '^SUBSCRIBE$' "$dir/log")" 1 "the interface subscribes"
check "$(grep -c '^STATUS$' "$dir/log")" 2 "both ask for the status"
exit $fail
