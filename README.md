# tundra-icelink

Network tool of Tundra OS: a terminal interface in frost over tundra-networkd,
tundra-icewall and tundra-ip, with a subcommand for everything it does. Its
design is in ADR-060 of [Tundra-OS](https://github.com/CarlosDZ/Tundra-OS).

## Usage

```
icelink
icelink --version
```

## Confinement

`2755 root:network`, so that only it opens the socket of tundra-networkd.

## Exit status

`0` on success, `1` when it cannot do what was asked, `2` on invalid usage.

## Tests

`make check-unit` builds and runs the unit tests with ASan and UBSan.
`make check` adds the tests of the built program.
