# Release-Test und Release-Ablauf (AP11, M4)

## Pakete

Der Workflow **Release** (`.github/workflows/release.yml`) baut zwei Pakete:

| Paket | Datei | Inhalt |
| --- | --- | --- |
| Linux | `ScratchNotes-<Version>-x86_64.AppImage` | Programm, ONNX Runtime, Verovio-Schriften, Symbol, Desktop-Eintrag. ALSA, FreeType und fontconfig kommen vom System, JACK wird genutzt, wenn es läuft. Gebaut auf Ubuntu 24.04, braucht also glibc ≥ 2.39 (Ubuntu 24.04, Debian 13, Fedora 40 und neuer). |
| Windows | `ScratchNotes-<Version>-Setup.exe` | Inno-Setup-Installer: Programm mit ASIO, ONNX Runtime, Verovio-Schriften, Startmenü-Eintrag, optional Desktop-Verknüpfung, Deinstallation über die Windows-Einstellungen. Installation für alle Benutzer oder nur für den eigenen (fragt der Installer). Keine weitere Laufzeit nötig. |

Die Versionsnummer steht nur in `CMakeLists.txt` (`project(ScratchNotes VERSION …)`); daraus entstehen der Über-Dialog und die Paketnamen.

**Ausprobieren ohne Release:** GitHub → *Actions* → *Release* → *Run workflow* (oder ein Pull Request, der `packaging/` ändert). Die Pakete liegen danach als Artefakte *ScratchNotes-AppImage* und *ScratchNotes-Windows-Installer* am Lauf. Der Workflow startet das AppImage 15 Sekunden unter Xvfb und installiert den Installer still in einen Testordner.

**AppImage starten:** `chmod +x ScratchNotes-*.AppImage` und dann `./ScratchNotes-*.AppImage`. Fehlt FUSE (Meldung „dlopen(): error loading libfuse.so.2“), entweder `libfuse2` installieren (Ubuntu: `sudo apt install libfuse2t64`) oder mit `--appimage-extract-and-run` starten.

## Release-Ablauf

1. Alle Punkte unten auf beiden Systemen bestanden, Befunde als Issues behoben.
2. In `CMakeLists.txt` die Version setzen (z. B. `VERSION 1.0.0`), per Pull Request nach `main`.
3. Auf `main` das Tag setzen und pushen: `git tag v1.0.0 && git push origin v1.0.0`.
4. Der Workflow prüft, dass Tag und Version übereinstimmen, baut beide Pakete und legt einen **Release-Entwurf** mit automatisch erzeugten Notizen an.
5. Entwurf unter *Releases* prüfen, Notizen ergänzen, veröffentlichen.

## R1 Installation

Ergebnis je Zeile: ✓, ✗ (Issue anlegen, z. B. „R1.2: …“) oder –.

| Nr. | Schritt | Erwartet | Ergebnis |
| --- | --- | --- | --- |
| 1.1 | Windows 11: `Setup.exe` starten, Sprache Deutsch, Lizenz bestätigen, Desktop-Verknüpfung anhaken | Installation ohne Fehlermeldung; SmartScreen-Warnung („unbekannter Herausgeber“) ist erwartet, da der Installer nicht signiert ist | |
| 1.2 | Programm über das Startmenü starten | Fenster mit Symbol in der Taskleiste, Über-Dialog nennt die Version | |
| 1.3 | Windows: über *Einstellungen → Apps* deinstallieren | Programmordner weg; Einstellungen in `%APPDATA%\ScratchNotes` und Projekte bleiben | |
| 1.4 | Linux: AppImage ausführbar machen und starten | Fenster öffnet sich, Über-Dialog nennt die Version | |
| 1.5 | Linux: in einem Projekt eine Aufnahme transkribieren und die Notenansicht öffnen | Noten erscheinen (ONNX Runtime und Verovio-Schriften aus dem Paket) | |

## R2 Bedienbarkeit (Q-11)

Q-11: **Vom Programmstart bis zur laufenden Aufnahme einer Stimme in ≤ 30 s, ohne Anleitung.**

Durchführung: eine Person, die Scratch Notes noch nicht kennt (z. B. der zweite Gitarrist), mit angeschlossener Gitarre am Interface. Einweisung nur: „Nimm bitte etwas auf.“ Keine Hilfe während des Versuchs. Die Zeit läuft ab dem Doppelklick auf das Programm und endet, wenn die Aufnahme läuft (Zeit läuft hoch, Wellenform wächst). Zwei Durchgänge: einmal mit frischen Einstellungen (vorher den Einstellungsordner umbenennen: Windows `%APPDATA%\ScratchNotes`, Linux `~/.config/ScratchNotes`), einmal mit den gespeicherten.

| Nr. | Durchgang | Erwartet | Zeit | Wo gezögert? |
| --- | --- | --- | --- | --- |
| 2.1 | Windows, frische Einstellungen | ≤ 30 s | ___ s | |
| 2.2 | Windows, gespeicherte Einstellungen | ≤ 30 s | ___ s | |
| 2.3 | Linux, frische Einstellungen | ≤ 30 s | ___ s | |
| 2.4 | Linux, gespeicherte Einstellungen | ≤ 30 s | ___ s | |

Jedes Zögern über 5 Sekunden (Knopf nicht gefunden, falsches Gerät, Meldung unklar) als Issue „R2: …“ festhalten, auch wenn die 30 s gehalten wurden.

## R3 Abnahme M4 (Pflichtenheft 10.2)

| Nr. | Szenario | Erwartet | Ergebnis |
| --- | --- | --- | --- |
| 3.1 | Taktart umstellen, ein Beat-Raster durch Mitklopfen (B) korrigieren | Noten werden neu gesetzt, Notenkorrekturen bleiben | |
| 3.2 | Zwei Stimmen gleichzeitig aufnehmen (SSL 12, DI-Box) | zwei Stimmen mit je DI und bearbeitetem Take, gemeinsames Raster | |
| 3.3 | Szenarien M1–M3 auf Windows mit ASIO (siehe `docs/Windows-Test.md` W1–W6) | bestanden | |
| 3.4 | Dauertest (`docs/Dauertest.md` D2 und D3) | 30 Minuten ohne XRun und ohne zu langsame Callbacks | |
| 3.5 | PDF- und SVG-Export, Bends und Slides an einer eigenen Aufnahme | PDF druckbar, Bends/Slides erkannt oder Abweichungen als Issue | |
