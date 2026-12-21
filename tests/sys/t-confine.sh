#!/bin/sh
fail=0
dir=build/test/setgid
rm -rf "$dir"
mkdir -p "$dir"
trap 'rm -rf "$dir"' EXIT

check() {
	if [ "$1" = "$2" ]; then
		echo "ok - $3"
	else
		echo "not ok - $3 (got '$1', want '$2')"
		fail=1
	fi
}

gid=$(id -g)
group=$(id -G | tr ' ' '\n' | grep -vx "$gid" | head -1)
icelink=$dir/icelink
cp build/test/plain/icelink "$icelink"
if [ -z "$group" ] || ! chgrp "$group" "$icelink" ||
	! chmod 2755 "$icelink"; then
	echo "ok - # skip no second group to make icelink setgid"
	exit 0
fi

run() {
	printf '%s\n' "$@" | ICELINK_NETD=$dir/none \
		ICELINK_IP=$PWD/tests/tools/ids.sh ICELINK_HEADLESS=40x10 "$icelink"
}

check "$(run ids | head -1)" "gid $gid egid $group" \
	"the interface keeps the group of its file"
out=$(run 'ip link show')
check "$(printf '%s\n' "$out" | grep '^Gid:' | tr -s '\t ' ' ')" \
	"Gid: $gid $gid $gid $gid" "what it runs has let the group go"
check "$(printf '%s\n' "$out" | grep -c '^fd .*socket')" 0 \
	"and holds none of its sockets"
check "$(printf '%s\n' "$out" | grep '^status')" "status 0" \
	"tundra-ip runs"
check "$(run 'ip link set mac 02:00:00:00:00:01 on lo' | grep '^status')" \
	"status -1 refused" "a tundra-ip that changes something is refused"
run exec >/dev/null 2>&1
check $? 159 "the interface itself cannot run anything"
exit $fail
