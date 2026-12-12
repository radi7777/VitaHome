#!/bin/sh
# Test und Vorschaubilder am Mac (braucht: brew install freetype pkgconf)
cd "$(dirname "$0")/.." && rm -rf host/out && mkdir -p host/out/neu
python3 tools/check_lang.py || exit 1
cc -std=gnu11 -O1 -g -fsanitize=address,undefined -Wall -Wextra -o host/out/test host/test.c host/gfx_host.c \
   host/platform_host.c src/ui.c src/menu.c src/draw.c src/dash.c src/ha.c src/util.c src/lang.c src/websetup.c \
   $(pkg-config --cflags --libs freetype2) -lcurl -lpthread -lm 2>&1 | grep -v 'ld: warning'
python3 host/mock_ha.py 18123 127.0.0.1 host/out/stop > host/out/mock.log &
sleep 1; host/out/test "${1:-examples/dashboards.de.txt}" host/out/neu host/out/stop; rc=$?
touch host/out/stop; wait
exit $rc
