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
build/test/tools/fake-netd "$sock" tests/data/netd-subs "$dir/log" &
pid=$!
for i in 1 2 3 4 5 6 7 8 9 10; do
	[ -S "$sock" ] && break
	sleep 0.1
done

il() {
	ICELINK_NETD=$sock ICELINK_IP=$PWD/tests/tools/fake-ip.sh \
		build/test/icelink "$@" 2>"$dir/err"
}

out=$(il networks)
check $? 0 "networks exits 0"
check "$out" "scan wlp3s0 12
network wlp3s0 02:00:00:00:01:00 2437 -48 wpa2 500-cafe cafe
network wlp3s0 02:00:00:00:03:00 2412 -60 open - Libre
network wlp3s0 02:00:00:00:02:00 5180 -70 wpa2 - Hotel%20Sol
network wlp3s0 02:00:00:00:05:00 2437 -55 enterprise - Uni" \
	"networks gives the last list with its age"

out=$(il scan wlp3s0)
check $? 0 "scan exits 0"
check "$out" "scan wlp3s0 0
network wlp3s0 02:00:00:00:03:00 2412 -60 open - Libre" \
	"scan waits for its interface and gives the new list"

check "$(il connect 100-casa)" "100-casa" "connect by the whole name"
check "$(grep -c '^CONNECT 100-casa$' "$dir/log")" 1 "and connects it"
check "$(il connect casa)" "100-casa" "by its text too"
il connect cafe >/dev/null
check $? 1 "two profiles with that text exit 1"
check "$(cat "$dir/err")" "icelink: several profiles match: 500-cafe 510-cafe" \
	"and say which"
check "$(il connect Libre)" "500-libre" "an open network makes its profile"
check "$(grep -c '^CONNECT 500-libre wlp3s0$' "$dir/log")" 1 "and connects it"
check "$(printf 'secret 12\n' | il connect 'Hotel Sol')" "520-hotel-sol" \
	"a protected one takes its password from the input"
check "$(grep -c '^CONNECT 520-hotel-sol wlp3s0$' "$dir/log")" 1 \
	"and connects it"
il connect Uni >/dev/null
check "$?:$(cat "$dir/err")" "1:icelink: enterprise networks are not supported" \
	"enterprise is refused"
il connect Nada >/dev/null
check "$?:$(cat "$dir/err")" "1:icelink: no profile or network Nada" \
	"nothing with that name"
il connect 510-cafe >/dev/null
check "$?:$(cat "$dir/err")" "1:icelink: unknown command" \
	"a refusal of tundra-networkd is said"

il disconnect enp8s0
check $? 0 "disconnect"
il disconnect 'a b'
check $? 2 "an interface with a space is no interface"
il wifi off
check "$?:$(grep -c '^AIRPLANE on$' "$dir/log")" "0:1" "wifi off is the airplane mode"
il wifi maybe
check $? 2 "wifi takes on or off"

check "$(il virtual)" "docker0 bridge DOWN - docker 172.17.0.1/16
veth1a2b veth UP docker0 docker -
wg0 wireguard UNKNOWN - - 10.66.0.2/32" "virtual lists what tundra-ip shows"
exit $fail
