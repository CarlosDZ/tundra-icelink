# tundra-icelink

Network tool of Tundra OS: a terminal interface in frost over tundra-networkd,
tundra-icewall and tundra-ip, with a subcommand for everything it does. Its
design is in ADR-060 of [Tundra-OS](https://github.com/CarlosDZ/Tundra-OS).

## Usage

```
icelink
icelink status
icelink networks [interface]
icelink scan [interface]
icelink connect <name> [interface]
icelink disconnect <interface>
icelink wifi on|off
icelink virtual
icelink profiles
icelink profile show|delete|fingerprint <profile>
icelink profile keys
icelink profile new <key> <value>...
icelink profile set <profile> <key> <value>...
icelink profile rename <profile> <text>
icelink profile order <profile> <number>|up|down
icelink base [interface]
icelink base set <interface> [<key> <value>]...
icelink tor
icelink tor on [interface] [obfs4|snowflake|meek|file|none]
icelink tor off|profile [interface]
icelink tor circuits [text]
icelink tor newnym
icelink bridges [profile] [obfs4|webtunnel]
icelink rules
icelink rule add in|out allow|deny [<key> <value>]...
icelink rule set <id> in|out allow|deny [<key> <value>]...
icelink rule delete <id>
icelink rule order <id> <place>|up|down
icelink onion close|open <service>
icelink out allow|deny|file
icelink --version
```

Without arguments, icelink opens its interface, which runs only in frost
(`TERM=frost`); elsewhere it says so and lists the subcommands. The
subcommands draw nothing and work in any terminal and over ssh. `tome icelink`
is its manual, from `/usr/share/tundra/tome/icelink.tome`.

| Subcommand | Prints |
|------------|--------|
| `status` | One line per interface: name, state, profile, address, `alert` while an alert of tundra-networkd is pending on it, and network (`%XX`), each `-` when it has none |
| `networks` | The last list, without searching: `scan <interface> <seconds old>` (`-` before the first), then `network <interface> <bssid> <MHz> <dBm> <security> <profile> <name>` per access point |
| `scan` | Searches, waits for the results of that interface, and prints as `networks` |
| `connect` | Connects the profile of that name, whole (`500-cafe`) or its text (`cafe`). Without one, the visible network of that name: it makes its profile, asking the password on the terminal (or reading a line of the input) if it has one, and connects it. Prints the profile. Several that match, and networks it cannot join, exit 1 |
| `disconnect` | Releases the connection of the interface |
| `wifi` | `off` turns every radio off, the airplane mode; `on` turns them on |
| `virtual` | One line per virtual interface: name, kind, state, what it is joined to, who made it (deduced) and its addresses |
| `profiles` | One line per profile, in its order: `profile <name> active\|- <interface> <tor> <mac> <network>`, or `profile <name> ! <key> <error>`; then `base <interface> <tor> <mac>` per interface |
| `profile show` | Its keys, one `<key> <value>` per line, values in `%XX`. One with an error prints what was read of it, says the error and exits 1 |
| `profile keys` | The keys tundra-networkd takes: `<key> <file> <required> <values> <free kind>` |
| `profile new` | Makes a profile and prints the name tundra-networkd gave it |
| `profile set` | Changes those keys and keeps the rest; `-` removes one |
| `profile rename` | Changes the text of the name and keeps its number; prints `<old> <new>` for each profile renamed |
| `profile order` | Gives it that number or moves it a place; prints as `rename` |
| `profile delete` | Disconnects it if active, and deletes it |
| `profile fingerprint` | Takes the strongest networks around its interface as the fingerprint of a hidden network, saves it and prints it |
| `base` | The base of each interface: `base <interface> <key> <value>...` |
| `base set` | Replaces the base of the interface; it needs root, and asks for it through sudo |
| `tor` | `tor <state> <progress> <interface> <bridge> <from> <guards>`, the guards as `<usable>/<listed>`, each `-` when it has none |
| `tor on` | Puts the connection of the interface, or the only one there is, through Tor until it disconnects, with that bridge or the one of its profile |
| `tor off` | Takes it out of Tor until it disconnects |
| `tor profile` | Gives it back to what its profile says |
| `tor circuits` | One line per circuit: `circuit <id> <state> <purpose> pq\|- <countries> <names> <path> <program marks> <target marks> <program> <target>`, the last two in `%XX`, the marks as tundra-libsafetext names them; with a text, those whose program or target has it |
| `tor newnym` | Asks a new identity: the next connections take new circuits |
| `bridges` | Asks torproject.org for bridges, obfs4 unless said, and saves them in the profile, or the active one: shows the captcha in frost and reads the answer from the input, again while it is wrong. Prints `bridges <profile> <count>`. Out of frost it says so and exits 1; Ctrl+C cancels |
| `rules` | The policy of tundra-icewall in the order it applies, as `tundra-icewall list` prints it |
| `rule add` | Adds a rule after the added ones of its direction, with the keys `interface`, `protocol`, `port`, `from`, `to` and `profile` (lists without spaces: `tcp,udp`, `22,8000-8100`). Prints its `added` line |
| `rule set` | Replaces an added rule whole; prints as `rule add` |
| `rule delete` | Deletes an added rule |
| `rule order` | Gives an added rule that place among the added ones of its direction, or moves it one |
| `onion` | Cuts or lets through what tor delivers to an onion service, named as `rules` lists it |
| `out` | The default of the output; `file` goes back to the one of the files |

What tundra-networkd only takes from root, an `allow` without a profile,
opening the output and opening a service again, is asked again through sudo.

Values go as they are, not in `%XX`. A passphrase goes as `passphrase ?` and is
asked on the terminal, or read as a line of the input; `passphrase -` removes it.

## Keys

| Where | Keys |
|-------|------|
| Menu | `1` Network, `2` Profiles, `3` Tor, `4` Icewall; also `h` `j` `k` `l` and Enter, and the click |
| Network | `h` `l` along a branch, `j` `k` to the next one. `c` connects, `d` disconnects, `s` searches, `t` puts the connection through Tor or takes it out, `w` turns the airplane mode on or off for every radio, `p` goes to the profile of the network. Enter connects a found network or opens `+N more`. Tab passes between the interfaces and the virtual ones |
| Password | Enter connects, Esc leaves the field, Ctrl+R held shows it |
| Profiles | `j` `k` move, Enter edits, `n` makes one, `r` renames, `m` gives it a number, `J` `K` move it down and up, `x` twice deletes |
| Editor | `j` `k` move, Enter changes the row, Ctrl+S saves, Esc with changes asks before dropping them. Over the fingerprint, Enter takes the networks around. Over `mac-vendor`, Enter opens its list: `j` `k` and Enter take one, Esc closes it; in a field, Enter sets it, Esc leaves it, Ctrl+R held shows a passphrase |
| Tor | `j` `k` between circuits, `h` `l` along one from its entry to its exit. `/` finds the circuit of a program or target, `n` asks a new identity, `b` asks bridges to torproject.org through its captcha |
| Icewall | `h` `l` between the columns, `j` `k` along one. Enter edits an added rule, `n` makes one in the direction of the column, `x` twice deletes it, `m` gives it a place, `J` `K` move it down and up. Space closes or opens an onion service, or the output |
| Every section | Esc goes back to the menu |
| Anywhere | `q` quits, except in a field; with unsaved changes it asks first. Ctrl+C quits always |

Network is a map of the ways to internet: one branch per interface, with its
network and internet, and the networks found hanging from its wifi interface,
those with a profile first, then by signal; six are shown, the rest in
`+N more`. A network without a profile asks only for its password, if it has
one, and tundra-networkd makes its profile from the base. The card of the
cursor says more and the keys that work on it. A network goes by the safe form
of its name that tundra-networkd gives, with the marks of a suspicious one in
red; the raw one is only sent back to connect. The card of an interface gives
its mac with the kind of device and maker it passes for, as `(phone · apple)`
or `(private)`, and those of its base. The virtual interfaces are read from
tundra-ip and only seen.

Profiles lists them in their order, the active one with a dot and those with
an error with `!`, each with its mac and, for a random or stable one, the kind
of device and maker it passes for (`phone · apple`), and after them the base
of each interface, marked root. The editor works on a draft: one row per key
it has, and one to add the missing ones, all as tundra-networkd lists them.
With `mac` random or stable, two rows follow it: `mac-device`, the kind of
device, in pills, and `mac-vendor`, the maker, in a list with what each one
makes: `private` first, the private address phones use today, then the makers
of that kind in the catalogue of tundra-networkd (`VENDORS`), by name. A kind
the maker does not make unsets the maker, and says so. With `mac` keep or an
address, neither row shows nor is saved. Nothing is saved until Ctrl+S, which
sends the whole profile; a refusal shows next to its row. A base is saved
through `sudo -A`, with the credentials window of the session
(`SUDO_ASKPASS`); without one, icelink says what to run in a terminal.

In Network, a connection through Tor has a Tor node between its network and
internet, with the progress while it starts. Tor draws the circuits on a map
of the world, the chosen one whole and over the others, and lists them under
it, each with its relays, their countries, and the program and target it
carries; the card of the relay under the cursor goes beside the map. The
bridges asked with `b` are saved in the active profile or the one chosen.

Icewall has two columns, In and Out, each in the order it applies: the fixed
rules of icewall dimmed, those of the files marked root, and the added ones,
which change here. One tied to a profile that is not connected is dimmed. The
onion services open the input; the default closes the output. In Tor mode a
line above says that the rules of the files and the added ones do not apply.
A new rule takes the profile of the connection, if there is one. Its editor
is the one of the profiles; what needs root is saved through `sudo -A` as a
base is.

The map is `/usr/share/tundra-icelink/worldmap.toa`, built from
`data/worldmap.toas`, and `countries` beside it gives the point of each
country in its pixels, one `<code> <x> <y>` per line. Without them, Tor shows
only the list.

A blinking `!` marks what a pending alert of tundra-networkd affects; the
alert itself is seen and answered in tundra-flare.

## Confinement

`2755 root:network`, so that only it opens the socket of tundra-networkd.
Before anything else it splits in two. A launcher lets the group go
(`setresgid`) and runs, when asked over a socket pair, only `sudo -A icelink`
with a known subcommand that needs root, and the tundra-ip commands that read:
`link show`, `addr show` and `route show`. The rest keeps the group, in a
seccomp filter that kills it on running a program, tracing another, mounting
and the like, and refuses any socket but `AF_UNIX` and executable memory.

## Exit status

`0` on success, `1` when it cannot do what was asked, `2` on invalid usage.

## Tests

`make check-unit` builds and runs the unit tests with ASan and UBSan.
`make check` reads the tome with `../tundra-tome/tome` when it is there
(`TOME`, and `TOME_LIB` for its library), and adds the tests of the built
program, against a fake tundra-networkd on a socket of its own, and a setgid
copy of it with a second group of the user, if there is one.

Both build against `../tundra-libblueice` when it is there, already built,
and against the installed library otherwise. `BLUEICE_DEV=<directory>` names
another tree. The map is built with the `toa` of `../tundra-libtoa` and
`../tundra-libconf` in the same way (`TOA_DEV`, `CONF_DEV`), or the installed
one; the tests of the program read it from `build/share`. The setgid copy loads it from a copy in `build/test/lib`: in
secure mode the loader ignores `LD_LIBRARY_PATH`, and a FUSE mount without
`allow_other` refuses a process whose group is not the one that mounted it.
