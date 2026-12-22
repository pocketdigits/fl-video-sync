# FL Video Sync

Plugin für FL Studio (VST3, auf dem Mac zusätzlich AU), das ein Video Bild für Bild an die
FL-Studio-Timeline koppelt – für Sounddesign zu Videos direkt in FL Studio.

**[⬇ Download (Mac & Windows)](https://github.com/pocketdigits/fl-video-sync/releases/latest)**

Fehler gefunden oder eine Idee? Schreib ein [Issue](https://github.com/pocketdigits/fl-video-sync/issues) oder eine Nachricht auf Instagram an [@pocket.digits](https://www.instagram.com/pocket.digits/).

## Funktionen

- Video laden (Button oder per Drag & Drop aufs Bild): MP4, MOV, M4V; unter Windows zusätzlich AVI, WMV, MKV
- Das Video folgt der FL-Timeline beim Abspielen, Pausieren, Scrubbing und Springen – das angezeigte
  Bild ist immer exakt das zur Position gehörende Einzelbild
- **Clip-Start**: welche Videostelle bei FL 0:00 zu sehen ist (z. B. `0:10` → FL 0:00 = Video 0:10;
  negative Werte lassen das Video später beginnen). Mit `<` / `>` bildgenau verschieben
- **Sync-Modus**: *Frame-genau* (60 Aktualisierungen/s), *Ausgewogen* (30/s, Standard),
  *Sparsam* (15/s, halbe Auflösung, für schwächere Rechner)
- **Videoton**: Der Ton des Videos läuft sample-genau synchron über den Mixer-Kanal des Plugins
  (abschaltbar; Lautstärke unter „Mehr …“)
- **Größe**: Fenster frei ziehen oder Voreinstellungen wählen; „Eigenes Fenster“ zeigt das Video in
  einem separaten Fenster (z. B. auf einem zweiten Bildschirm)
- **Play/Pause**: Vorschau, solange FL Studio gestoppt ist. Läuft FL Studio, hat die Timeline Vorrang
- Alle Einstellungen und der Videopfad werden im FL-Projekt gespeichert

## Benutzung in FL Studio

1. Plugin als Effekt in einen freien Mixer-Insert laden (*FL Video Sync*)
2. Video laden
3. FL Studio in den **Song-Modus** schalten (im Pattern-Modus meldet FL die Pattern-Position)
4. Abspielen oder in der Playlist klicken/scrubben – das Video folgt

Tipp: Wirkt das Bild minimal zu früh oder zu spät gegenüber dem Ton (abhängig vom Audio-Puffer),
unter „Mehr …“ den *Bild-Feinabgleich* anpassen.

## Installation

Beide Installer gibt es unter [Releases](https://github.com/pocketdigits/fl-video-sync/releases/latest).

**macOS** (11 oder neuer, Apple Silicon und Intel): `FL-Video-Sync-<Version>-macOS.pkg` doppelklicken.
Installiert VST3 und AU nach `/Library/Audio/Plug-Ins/`. Kommt die Meldung „kann nicht geöffnet
werden, da der Entwickler nicht verifiziert ist“: *Systemeinstellungen → Datenschutz & Sicherheit →
ganz unten „Trotzdem öffnen“* klicken und die .pkg erneut öffnen.

**Windows** (64 Bit): `FL-Video-Sync-<Version>-Windows-Setup.exe` ausführen (installiert nach
`C:\Program Files\Common Files\VST3\`, deinstallierbar über *Einstellungen → Apps*). Erscheint
„Der Computer wurde durch Windows geschützt“: *Weitere Informationen → Trotzdem ausführen*.

Danach in FL Studio *Options → Manage plugins → Find plugins*.

## Updates

Ab Version 1.1.0 fragt das Plugin beim Öffnen höchstens einmal am Tag bei GitHub nach der neuesten
Versionsnummer und zeigt bei einem Update einen Hinweis mit Download-Link. Es sendet keine Daten über
dich und installiert nichts selbst. Abschalten: „Mehr …“ → *Bei neuen Versionen benachrichtigen*.
Version 1.0.0 hat diese Funktion noch nicht.

## Bauen

Voraussetzungen: CMake ≥ 3.22, macOS mit Xcode bzw. Windows mit Visual Studio 2022.
JUCE wird automatisch heruntergeladen (oder aus einem lokalen Ordner `JUCE/` verwendet).

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Ergebnis: `build/FLVideoSync_artefacts/Release/`.

Automatische Tests (macOS): `cmake -S . -B build-tests -DFLVS_BUILD_TESTS=ON` und
`build-tests/SyncTests_artefacts/Release/SyncTests` ausführen. Der Test erzeugt ein Video, in dem
jedes Bild seine Nummer trägt, und prüft Bildgenauigkeit beim Abspielen und Springen sowie die
Synchronität des Tons.

Bei jedem Push baut GitHub Actions (`.github/workflows/build.yml`) die Installer für Windows
(Inno Setup, `Installer/windows.iss`) und macOS (`Installer/build_mac_pkg.sh`); sie liegen danach
unter *Actions → Artifacts*. Ein Versions-Tag (z. B. `v1.0.0`) veröffentlicht beide als Release.

## Technik

- Eigene Dekodierung statt Player: AVFoundation (macOS) bzw. Media Foundation (Windows). Ein
  Hintergrund-Thread dekodiert fortlaufend ein Bild im Voraus; bei Sprüngen sucht er das vorherige
  Schlüsselbild und dekodiert bis zum exakten Bild vor
- Die FL-Position kommt pro Audioblock vom Host und wird zwischen den Blöcken hochgerechnet
- Die Tonspur wird beim Laden einmal in eine WAV-Zwischendatei im Temp-Ordner dekodiert
  (automatische Bereinigung nach 14 Tagen) und dann positionsgenau abgespielt

## Signierung

- **macOS**: Die Plugins sind nur ad-hoc signiert, nicht mit einer Apple-Developer-ID notarisiert.
  Deshalb die Gatekeeper-Meldung bei der Installation
- **Windows**: Ohne Code-Signing-Zertifikat zeigt Windows eine SmartScreen-Warnung

## Lizenz

© 2026 pocketdigits. Veröffentlicht unter der [GNU Affero General Public License v3.0](LICENSE).
Gebaut mit [JUCE](https://juce.com) (AGPLv3). FL Studio ist eine Marke von Image-Line, dieses
Projekt steht in keiner Verbindung zu Image-Line. VST ist eine Marke der Steinberg Media
Technologies GmbH.
