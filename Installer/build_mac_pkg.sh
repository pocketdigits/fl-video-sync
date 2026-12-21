#!/bin/bash
# Baut den Mac-Installer (.pkg) aus dem Release-Build.
# Installiert VST3 + AU systemweit nach /Library/Audio/Plug-Ins/.
# Aufruf: Installer/build_mac_pkg.sh   → Ergebnis: build/FL-Video-Sync-<Version>-macOS.pkg
set -euo pipefail
cd "$(dirname "$0")/.."

VERSION=$(sed -n 's/^project(FLVideoSync VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
ART="build/FLVideoSync_artefacts/Release"
WORK="build/pkg"
OUT="build/FL-Video-Sync-${VERSION}-macOS.pkg"

rm -rf "$WORK"
mkdir -p "$WORK/root/Library/Audio/Plug-Ins/VST3" "$WORK/root/Library/Audio/Plug-Ins/Components" "$WORK/scripts"
ditto --norsrc --noextattr --noqtn "$ART/VST3/FL Video Sync.vst3"      "$WORK/root/Library/Audio/Plug-Ins/VST3/FL Video Sync.vst3"
ditto --norsrc --noextattr --noqtn "$ART/AU/FL Video Sync.component"   "$WORK/root/Library/Audio/Plug-Ins/Components/FL Video Sync.component"

# Beide Bundles vollständig ad-hoc signieren (Pflicht auf Apple Silicon) und Attribute entfernen
for b in "$WORK"/root/Library/Audio/Plug-Ins/*/"FL Video Sync".*; do
  xattr -cr "$b"
  codesign --force --deep --sign - "$b"
  codesign --verify --deep --strict "$b"
done

# AU-Cache auffrischen, damit Hosts das neue Plugin sofort sehen
cat > "$WORK/scripts/postinstall" <<'EOF'
#!/bin/bash
killall -9 AudioComponentRegistrar 2>/dev/null || true
exit 0
EOF
chmod +x "$WORK/scripts/postinstall"

# Bundles nicht "relocatable": sonst installiert macOS an den Ort einer schon vorhandenen Kopie
pkgbuild --analyze --root "$WORK/root" "$WORK/components.plist" >/dev/null
n=$(/usr/libexec/PlistBuddy -c "Print" "$WORK/components.plist" | grep -c "RootRelativeBundlePath")
for ((i=0; i<n; i++)); do
  for key in BundleIsRelocatable BundleIsVersionChecked; do
    /usr/libexec/PlistBuddy -c "Delete :$i:$key" "$WORK/components.plist" 2>/dev/null || true
    /usr/libexec/PlistBuddy -c "Add :$i:$key bool false" "$WORK/components.plist"
  done
done

pkgbuild --root "$WORK/root" --component-plist "$WORK/components.plist" \
  --scripts "$WORK/scripts" --identifier io.github.pocketdigits.flvideosync.pkg --version "$VERSION" \
  --install-location / "$WORK/FLVideoSync-component.pkg"

cat > "$WORK/distribution.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
  <title>FL Video Sync ${VERSION}</title>
  <options customize="never" require-scripts="false" hostArchitectures="arm64,x86_64"/>
  <domains enable_localSystem="true"/>
  <os-version min="11.0"/>
  <pkg-ref id="io.github.pocketdigits.flvideosync.pkg"/>
  <choices-outline><line choice="default"><line choice="io.github.pocketdigits.flvideosync.pkg"/></line></choices-outline>
  <choice id="default"/>
  <choice id="io.github.pocketdigits.flvideosync.pkg" visible="false"><pkg-ref id="io.github.pocketdigits.flvideosync.pkg"/></choice>
  <pkg-ref id="io.github.pocketdigits.flvideosync.pkg" version="${VERSION}" onConclusion="none">FLVideoSync-component.pkg</pkg-ref>
</installer-gui-script>
EOF

productbuild --distribution "$WORK/distribution.xml" --package-path "$WORK" "$OUT"
echo "Fertig: $OUT"
