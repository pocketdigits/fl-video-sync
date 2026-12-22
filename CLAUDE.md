# FL Video Sync: neue Version veröffentlichen

Installierte Plugins (ab 1.1.0) lesen das neueste GitHub-Release und zeigen Nutzern einen Hinweis, wenn
dessen Tag höher ist als ihre eigene Version (`Source/UpdateChecker.cpp`). Ein Push allein löst keinen Hinweis aus.

1. `git pull`: Es kann von mehreren Rechnern und Sitzungen aus gearbeitet werden.
2. Version in `CMakeLists.txt` erhöhen (`project(FLVideoSync VERSION x.y.z`).
3. „Neu in x.y.z“ in `.github/release-notes.md` anpassen.
4. Auf `main` pushen und warten, bis GitHub Actions die Installer für Windows und macOS gebaut hat.
5. Nach Freigabe durch den Besitzer: Tag `vx.y.z` pushen. GitHub Actions baut und veröffentlicht das Release.

- Tag und Version in `CMakeLists.txt` müssen gleich sein, sonst verschwindet der Hinweis nach dem Update nicht.
- Tags nur aus Zahlen und Punkten (`v1.2.0`), nicht `v1.2.0-beta`. Vorabversionen als „Pre-release“ markieren.
- Repository nicht umbenennen: Die Adresse steckt in den installierten Plugins.
- `PLUGIN_MANUFACTURER_CODE` und `PLUGIN_CODE` nicht ändern, sonst finden FL-Projekte das Plugin nicht mehr.
