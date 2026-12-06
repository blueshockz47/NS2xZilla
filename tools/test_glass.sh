#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
d="$(mktemp -d)"
trap 'rm -rf "$d"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Werror -Iswitch2/include tests/glass_layout.c -o "$d/glass"
"$d/glass"
python3 - <<'PY'
from pathlib import Path
src=Path("switch2/third_party/ftpd/ftp.c").read_text()
assert "227, \"Entering Passive Mode (%s)\\r\\n\"" in src
print("Existing PASV response regression PASS")
PY
cc -std=c11 -O2 -Wall -Wextra -Werror -Iswitch2/include -Iswitch2/src tests/glass_pixels.c -lm -o "$d/pixels"
"$d/pixels"
cc -std=c11 -O2 -Wall -Wextra -Werror -Iswitch2/include tests/usb_display.c -pthread -o "$d/usb_display"
"$d/usb_display"
cc -std=gnu11 -O2 -Wall -Wextra -Werror -Itests/usb/native_stub -Iswitch2/include \
  tests/usb/test_lifecycle.c switch2/src/zilla_usb.c switch2/third_party/usbdirect/status.c \
  -pthread -o "$d/usb_lifecycle"
"$d/usb_lifecycle"
