#!/bin/sh
version=$(grep '^version=' metapkg | cut -d= -f2)
fail=0

check() {
	if [ "$1" = "$2" ]; then
		echo "ok - $3"
	else
		echo "not ok - $3 (got '$1', want '$2')"
		fail=1
	fi
}

check "$(./icelink --version)" "tundra-icelink $version" \
	"--version prints the version"
./icelink --help >/dev/null
check $? 0 "--help exits 0"
./icelink -x 2>/dev/null
check $? 2 "an unknown option exits 2"
check "$(./icelink -x 2>&1 >/dev/null | head -1)" "usage: icelink" \
	"the usage goes to stderr"
./icelink status x 2>/dev/null
check $? 2 "status takes no argument"

out=$(TERM=xterm-256color ./icelink 2>&1 >/dev/null)
check $? 1 "outside frost the interface exits 1"
check "$(printf '%s\n' "$out" | head -1)" \
	"icelink: the interface needs frost; elsewhere, its subcommands:" \
	"and says it needs frost"
check "$(printf '%s\n' "$out" | grep -c '^  icelink status$')" 1 \
	"and lists the subcommands"
out=$(env -u TERM ./icelink 2>&1 >/dev/null)
check $? 1 "without TERM too"
exit $fail
