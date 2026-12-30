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
build/test/tools/fake-netd "$sock" tests/data/netd-profiles "$dir/log" &
pid=$!
for i in 1 2 3 4 5 6 7 8 9 10; do
	[ -S "$sock" ] && break
	sleep 0.1
done

export FAKE_SUDO_LOG="$dir/sudo"
il() {
	ICELINK_NETD=$sock ICELINK_IP=$PWD/tests/tools/fake-ip.sh \
		ICELINK_SUDO=$PWD/tests/tools/fake-sudo.sh \
		build/test/icelink "$@" 2>"$dir/err"
}
tui() {
	printf '%s\n' "$@" | ICELINK_NETD=$sock ICELINK_HEADLESS=${size:-100x24} \
		ICELINK_IP=$PWD/tests/tools/fake-ip.sh \
		ICELINK_SUDO=$PWD/tests/tools/fake-sudo.sh build/test/icelink
}
unset SUDO_ASKPASS
sent() { grep -c "^$1\$" "$dir/log"; }

check "$(il profiles)" "profile 100-casa active enp8s0 - - -
profile 500-cafe - wlp3s0 on random cafe
profile 510-ana - wlp3s0 - stable Casa%20Ana
profile roto ! dns line 6: invalid dns: x
base enp8s0 - -
base wlp3s0 - random" "profiles lists them and the bases"
check "$(il profile show 500-cafe | head -3)" "interface wlp3s0
ssid cafe
security wpa2" "profile show gives a key per line"
il profile show roto >/dev/null
check "$?:$(cat "$dir/err")" \
	"1:icelink: roto has an error: line 6: invalid dns: x" \
	"a broken one says why"
check "$(il profile keys | sed -n 4p)" "passphrase profile no - secret" \
	"profile keys"
check "$(il profile keys | grep '^mac-' | grep -v interfaces)" \
	"mac-vendor profile no any,private vendor
mac-device profile no laptop,phone,tablet,watch,printer,tv,console,speaker -" \
	"and the class and vendor of the mac"
il profile set 500-cafe autoconnect no tor on
check "$?:$(sent 'PROFILE-SET 500-cafe interface wlp3s0 ssid cafe security wpa2 address dhcp dns lease autoconnect no trusted no mac random tor on')" \
	"0:1" "profile set sends the whole profile with the change"
printf 'otra clave\n' | il profile set 500-cafe tor - passphrase '?'
check "$?:$(sent 'PROFILE-SET 500-cafe interface wlp3s0 ssid cafe security wpa2 address dhcp dns lease autoconnect yes trusted no mac random passphrase otra%20clave')" \
	"0:1" "- drops a key, ? asks for the passphrase"
il profile set 500-cafe passphrase clave
check "$?:$(cat "$dir/err")" "2:icelink: the passphrase goes as ?, and is asked" \
	"never in the arguments"
il profile set 500-cafe security wpa3
check "$?:$(cat "$dir/err")" "1:icelink: key security wpa3 needs a passphrase of 8" \
	"a refusal is said by its key"
check "$(il profile new interface enp8s0 address 10.0.0.2/24)" "500-enp8s0" \
	"profile new gives the name it got"
check "$(il profile rename 500-cafe bar)" "500-cafe 500-bar" "rename"
check "$(il profile order 500-cafe 300)" "500-cafe 300-cafe" "order by number"
il profile order 500-cafe 1000
check $? 2 "a number up to 999"
il profile delete 100-casa
check "$?:$(sent 'DISCONNECT enp8s0'):$(sent 'PROFILE-DELETE 100-casa')" \
	"0:1:1" "delete disconnects the active one first"
check "$(il profile fingerprint 500-cafe)" \
	"02:00:00:00:01:00,02:00:00:00:02:00" "profile fingerprint"
check "$(sent 'PROFILE-SET 500-cafe interface wlp3s0 ssid cafe security wpa2 address dhcp dns lease autoconnect yes trusted no mac random tor on fingerprint 02:00:00:00:01:00,02:00:00:00:02:00')" \
	1 "and saves it in the profile"
check "$(il base wlp3s0)" \
	"base wlp3s0 metric 600 table - carrier-grace - wifi yes mac random tor - mac-vendor - mac-device -" \
	"base"
il base set wlp3s0 mac stable
check "$?:$(cat "$dir/sudo")" "0:base set wlp3s0 mac stable" \
	"base set goes through sudo"

: >"$dir/log"
screen=$(tui wait 'keys 2' wait show)
check "$(printf '%s\n' "$screen" | grep -c '^    connected   100 casa  *enp8s0')" 1 \
	"the TUI lists them, the active one says so"
check "$(printf '%s\n' "$screen" | grep -c '^      root  *wlp3s0')" 1 \
	"and the bases"
check "$(printf '%s\n' "$screen" | grep -c '510 ana .* stable  phone · apple  manual$')" 1 \
	"the class and the vendor of a mac by it"

tui wait 'keys 2' wait 'keys j%0D' wait 'keys jjjjjj%0D%13' wait >/dev/null
check "$(sent 'PROFILE-SET 500-cafe interface wlp3s0 ssid cafe security wpa2 address dhcp dns lease autoconnect no trusted no mac random tor on')" \
	1 "Enter, a change and Ctrl+S save it"

screen=$(tui wait 'keys 2' wait 'keys j%0D' wait 'keys jjh%13' wait show)
check "$(printf '%s\n' "$screen" | grep -c 'security  *wpa3 .*  wpa3 needs a passphrase of 8')" \
	1 "the refusal goes by its row"

: >"$dir/sudo"
screen=$(tui wait 'keys 2' wait 'keys jjjjj%0D' wait 'keys jjl%13' wait show)
check "$(cat "$dir/sudo"):$(printf '%s\n' "$screen" | grep -c 'no credentials window in this session: run icelink base set wlp3s0')" \
	":1" "without SUDO_ASKPASS it says what to run"
export SUDO_ASKPASS=/bin/true
tui wait 'keys 2' wait 'keys jjjjj%0D' wait 'keys jjl%13' wait >/dev/null
check "$(cat "$dir/sudo")" "askpass
base set wlp3s0 metric 600 wifi yes mac stable" \
	"a base is saved through sudo -A"

: >"$dir/log"
screen=$(tui wait 'keys 2' wait 'keys j%0D' wait 'keys jjjjjjjjjhhhhhhh' show)
check "$(printf '%s\n' "$screen" | grep -c 'mac-device .*laptop .*phone .*tablet .*watch .*printer')" \
	1 "the classes of the mac as pills"
screen=$(size=100x42 tui wait 'keys 2' wait 'keys j%0D' wait 'keys jjjjjjjjjhhhhhhhj%0D' show)
check "$(printf '%s\n' "$screen" | awk '{ if (!c && match($0, /private +the private/)) c = RSTART
	if (c) { w = substr($0, c); sub(/ .*/, "", w); if (w == "") exit; printf "%s ", w } }')" \
	"private apple google hmd honor huawei mediatek motorola murata oneplus oppo qualcomm realme samsung sony tcl vivo xiaomi zte unset " \
	"the list, private first and only the makers of phones"
check "$(printf '%s\n' "$screen" | grep -c 'private  *the private address phones use today')" \
	1 "private says what it is"
tui wait 'keys 2' wait 'keys j%0D' wait 'keys jjjjjjjjjhhhhhhhj%0Dkkkkkkkkkkkkkkkkkk%0D%13' wait >/dev/null
check "$(sent 'PROFILE-SET 500-cafe interface wlp3s0 ssid cafe security wpa2 address dhcp dns lease autoconnect yes trusted no mac random tor on mac-vendor apple mac-device phone')" \
	1 "a class and a vendor of it, saved"
screen=$(tui wait 'keys 2' wait 'keys j%0D' wait 'keys jjjjjjjjjhhhhhhhj%0Dkkkkkkkkkkkkkkkkkk%0Dklll' show)
check "$(printf '%s\n' "$screen" | grep -c 'apple makes no printer: mac-vendor unset')" \
	1 "a class the vendor does not make unsets it"
exit $fail
