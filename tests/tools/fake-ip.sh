#!/bin/sh
data=$(dirname "$0")/../data
case "$1 $2" in
"link show") cat "$data/ip-links" ;;
"addr show") cat "$data/ip-addrs" ;;
"route show") cat "$data/ip-routes" ;;
*) exit 2 ;;
esac
