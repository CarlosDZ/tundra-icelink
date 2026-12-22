#!/bin/sh
tome=${TOME:-../tundra-tome/tome}
lib=${TOME_LIB:-../tundra-libtome/build}
if [ ! -x "$tome" ]; then
	echo "# skip: no tome at $tome"
	exit 0
fi
[ -d "$lib" ] && export LD_LIBRARY_PATH="$lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/home/.local/share/tundra/tome" "$tmp/man"
cp data/tomes/*.tome "$tmp/home/.local/share/tundra/tome/"
chmod 644 "$tmp/home/.local/share/tundra/tome/"*.tome

fail=0
for f in data/tomes/*.tome; do
	name=$(sed -n 's/^name = //p' "$f")
	want="$name - $(sed -n 's/^brief = //p' "$f")"
	got=$(HOME="$tmp/home" MANPATH="$tmp/man" "$tome" "$name" 2>"$tmp/err" |
		head -1)
	if [ "$got" = "$want" ] && [ ! -s "$tmp/err" ]; then
		echo "ok - the tome of $name"
	else
		echo "not ok - the tome of $name (got '$got', $(cat "$tmp/err"))"
		fail=1
	fi
done
exit $fail
