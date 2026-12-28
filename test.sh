#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# Tests on a Linux computer (gcc needed, about one minute). Nothing touches a phone.
set -e; cd "$(dirname "$0")"; mkdir -p out/flow
gcc -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined src/adapt/test/tconv.c src/adapt/conv.c -o out/tconv
out/tconv | tail -3 &
sh src/adapt/test/flow.sh "$PWD/out/flow" | grep -iE 'fail|exit|secret' &
wait
