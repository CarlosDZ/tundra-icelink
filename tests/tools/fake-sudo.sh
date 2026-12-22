#!/bin/sh
[ "$1" = -A ] && shift && echo askpass >>"$FAKE_SUDO_LOG"
shift 2
echo "$*" >>"$FAKE_SUDO_LOG"
[ -n "$FAKE_SUDO_ERR" ] && echo "$FAKE_SUDO_ERR" >&2
exit "${FAKE_SUDO_RC:-0}"
