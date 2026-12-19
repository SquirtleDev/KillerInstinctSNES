#!/bin/sh
# Fetch the pinned framework checkouts (snesrecomp + recomp-ui).
# The snapshot push cannot carry submodule gitlinks, so CI clones the
# exact pins from framework_pins.txt instead of `submodule update`.
set -eu
cd "$(dirname "$0")/.."
pin() { grep "^$1=" framework_pins.txt | cut -d= -f2; }
fetch() {
  dir="$1"; url="$2"; sha="$3"
  if [ -d "$dir/.git" ]; then echo "$dir already present"; return; fi
  rm -rf "$dir"
  git clone --filter=blob:none "$url" "$dir"
  git -C "$dir" checkout --detach "$sha"
  git -C "$dir" submodule update --init --recursive || true
}
fetch snesrecomp https://github.com/RetroPortingToolKit/snesrecomp.git "$(pin snesrecomp)"
fetch recomp-ui https://github.com/mstan/recomp-ui.git "$(pin recomp-ui)"
