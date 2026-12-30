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
build/test/tools/fake-netd "$sock" tests/data/netd-network "$dir/log" &
pid=$!
for i in 1 2 3 4 5 6 7 8 9 10; do
	[ -S "$sock" ] && break
	sleep 0.1
done

tui() {
	printf '%s\n' "$@" | ICELINK_NETD=$sock ICELINK_HEADLESS=100x24 \
		ICELINK_IP=$PWD/tests/tools/fake-ip.sh $icelink
}

screen=$(tui wait 'keys 1' wait show)
check "$(printf '%s\n' "$screen" | grep -c '^    enp8s0 cable \(─\)* 100 casa \(─\)* internet direct')" 1 \
	"the cable branch reaches internet"
check "$(printf '%s\n' "$screen" | grep -c '├ Casa Ana ')" 1 \
	"the found networks hang from the wifi one"
check "$(printf '%s\n' "$screen" | grep -c '└ Hotel Sol ')" 1 \
	"the last one closes the tree"

tui wait 'keys 1' wait 'keys jljj%0D' wait >/dev/null
check "$(grep -c '^PROFILE-NEW interface wlp3s0 ssid Libre$' "$dir/log")" 1 \
	"an open network makes its profile"
check "$(grep -c '^CONNECT 500-libre wlp3s0$' "$dir/log")" 1 \
	"and connects it"

screen=$(tui wait 'keys 1' wait 'keys jljjj%0Dsecret%2012' show \
	'keys %0D' wait)
check "$(printf '%s\n' "$screen" | grep -c 'password ●●●●●●●●●')" 1 \
	"the password is a dot each"
check "$(grep -c '^PROFILE-NEW interface wlp3s0 ssid Hotel%20Sol passphrase secret%2012$' "$dir/log")" 1 \
	"a protected network makes its profile with it"
check "$(grep -c '^CONNECT 520-hotel-sol wlp3s0$' "$dir/log")" 1 \
	"and connects it"

tui wait 'keys 1' wait 'keys js' wait >/dev/null
check "$(grep -c '^SCAN wlp3s0$' "$dir/log")" 1 "s searches on the wifi"
check "$(grep -c '^NETWORKS$' "$dir/log")" 5 \
	"each opening and the end of the search ask for the list"

tui wait 'keys 1' wait 'keys ld' wait >/dev/null
check "$(grep -c '^DISCONNECT enp8s0$' "$dir/log")" 1 "d disconnects"

tui wait 'keys 1' wait 'keys jw' wait >/dev/null
check "$(grep -c '^AIRPLANE on$' "$dir/log")" 1 "w turns the radios off"
check "$(grep -c '^STATUS$' "$dir/log")" 7 "and the status is asked again"

screen=$(tui wait 'keys 1' wait 'keys %09' show)
check "$(printf '%s\n' "$screen" | grep -c '^    docker0 bridge 172.17.0.1/16')" 1 \
	"Tab shows the virtual ones from tundra-ip"
check "$(printf '%s\n' "$screen" | grep -c '└ veth1a2b veth')" 1 \
	"with what is joined to them"
check "$(printf '%s\n' "$screen" | grep -c 'made by docker (deduced)')" 1 \
	"and who made them"
check "$(printf '%s\n' "$screen" | grep -c 'enp8s0')" 0 \
	"the plain ones are not virtual"

screen=$(tui wait 'keys 1' wait 'keys j' wait show)
check "$(printf '%s\n' "$screen" | grep -c 'mac 3c:22:fb:01:02:03 random (phone · apple)')" 1 \
	"the card says the class and the vendor of the mac"
check "$(printf '%s\n' "$screen" | grep -c 'base: tor -, mac random (private)')" 1 \
	"and of its base"
exit $fail
