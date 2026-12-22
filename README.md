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
icelink --version
```

Without arguments, icelink opens its interface, which runs only in frost
(`TERM=frost`); elsewhere it says so and lists the subcommands. The
subcommands draw nothing and work in any terminal and over ssh.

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

Values go as they are, not in `%XX`. A passphrase goes as `passphrase ?` and is
asked on the terminal, or read as a line of the input; `passphrase -` removes it.

## Keys

| Where | Keys |
|-------|------|
| Menu | `1` Network, `2` Profiles, `3` Tor, `4` Icewall; also `h` `j` `k` `l` and Enter, and the click. Esc quits |
| Network | `h` `l` along a branch, `j` `k` to the next one. `c` connects, `d` disconnects, `s` searches, `w` turns the airplane mode on or off for every radio, `p` goes to the profile of the network. Enter connects a found network or opens `+N more`. Tab passes between the interfaces and the virtual ones |
| Password | Enter connects, Esc leaves the field, Ctrl+R held shows it |
| Profiles | `j` `k` move, Enter edits, `n` makes one, `r` renames, `m` gives it a number, `J` `K` move it down and up, `x` twice deletes |
| Editor | `j` `k` move, Enter changes the row, Ctrl+S saves, Esc with changes asks before dropping them. Over the fingerprint, Enter takes the networks around. In a list, `j` `k` and Enter; in a field, Enter sets it, Esc leaves it, Ctrl+R held shows a passphrase |
| Every section | Esc goes back to the menu |
| Anywhere | Ctrl+C quits |

Network is a map of the ways to internet: one branch per interface, with its
network and internet, and the networks found hanging from its wifi
interface, those with a profile first, then by signal; six are shown, the rest
in `+N more`. A network without a profile asks only for its password, if it
has one, and tundra-networkd makes its profile from the base. The card of the
cursor says more and the keys that work on it. The virtual interfaces are read
from tundra-ip and only seen.

Profiles lists them in their order, the active one with a dot and those with
an error with `!`, and after them the base of each interface, marked root.
The editor works on a draft: one row per key it has, and one to add the
missing ones, all as tundra-networkd lists them. Nothing is saved until
Ctrl+S, which sends the whole profile; a refusal shows next to its row. A base
is saved through `sudo -A`, with the credentials window of the session
(`SUDO_ASKPASS`); without one, icelink says what to run in a terminal.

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
`make check` adds the tests of the built program, against a fake
tundra-networkd on a socket of its own, and a setgid copy of it with a second
group of the user, if there is one.

Both build against `../tundra-libblueice` when it is there, already built,
and against the installed library otherwise. `BLUEICE_DEV=<directory>` names
another tree. The setgid copy loads it from a copy in `build/test/lib`: in
secure mode the loader ignores `LD_LIBRARY_PATH`, and a FUSE mount without
`allow_other` refuses a process whose group is not the one that mounted it.
