#!/bin/sh
grep '^Gid:' /proc/self/status
ls -l /proc/self/fd/ | awk 'NR > 1 && $9 > 2 {print "fd", $9, $11}'
echo "args $*"
