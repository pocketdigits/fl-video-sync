#!/bin/bash
# Baut den Renderer und erzeugt Promo/FL-Video-Sync-Reel.mp4
# Braucht Promo/FL-Aufnahme.mov (Bildschirmaufnahme aus FL Studio, siehe flrec.swift)
set -euo pipefail
cd "$(dirname "$0")"
export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
mkdir -p .build
xcrun swiftc -O -swift-version 5 promo.swift -o .build/promo
.build/promo .build/reel-stumm.mp4
.build/promo --mux .build/reel-stumm.mp4 FL-Aufnahme.mov FL-Video-Sync-Reel.mp4
