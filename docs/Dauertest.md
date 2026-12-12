# Dauertest Aussetzerfreiheit (Q-03, AP11)

Q-03 verlangt: **30 Minuten Overdub mit 4 Stimmen à 2 Kanälen bei Buffer 128 ohne XRun.** Geprüft wird in zwei Stufen: offline ohne Audio-Gerät (Engine, Ring-Puffer, Schreib-Thread) und mit dem echten Interface.

## Was die Statusleiste zeigt

| Anzeige | Bedeutung |
| --- | --- |
| `XRuns: 0` | Aussetzer, die der Treiber meldet (`AudioIODevice::getXRunCount`). Fehlt die Angabe, zählt der Treiber keine (z. B. ALSA). |
| `Zu langsame Callbacks: 2` | Callbacks, die länger gerechnet haben, als ihr Puffer dauert (bei 128 Samples / 48 kHz: 2,67 ms). Das ist sehr wahrscheinlich ein hörbarer Aussetzer, auch wenn der Treiber nichts meldet. Erscheint nur, wenn es welche gab. |
| `… seit Aufnahmestart` | Während einer Aufnahme zählen beide Werte ab dem Start der Aufnahme, sonst seit dem Öffnen des Geräts. |
| `CPU 12 % (Spitze 30 %)` | Rechenzeit des Audio-Callbacks im Verhältnis zur Pufferdauer, Mittel und längster Callback der letzten halben Sekunde. Über 100 % ist ein Aussetzer. |

## D1 Offline-Dauertest (ohne Interface)

Das Programm `snotes_dauertest` (wird mit den Tests gebaut) spielt 30 Minuten Overdub durch die echte Audio-Engine: 4 Stimmen à 2 Kanäle werden aufgenommen und mitgehört, 4 frühere Stimmen spielen, der Klick läuft; Buffer 128, 48 kHz. Es prüft, dass kein Sample verloren geht, die Dateien vollständig sind und jeder Callback in seiner Pufferzeit bleibt.

```sh
cmake --preset debug -DSNOTES_DAUERTEST=ON
cmake --build --preset debug
ctest --test-dir build/debug -L dauertest --verbose        # 30 Minuten in Echtzeit
build/debug/tests/snotes_dauertest --minutes 30 --speed 0  # so schnell wie möglich
build/debug/tests/snotes_dauertest --minutes 30 --dir /tmp/dauertest  # mit echten WAV-Dateien (≈ 2,8 GB)
```

`--speed 1` taktet wie ein Gerät, so dass der Schreib-Thread wie im Programm mitläuft; `--speed 0` prüft nur Rechenzeit und Vollständigkeit. Ohne `--dir` werden die Bytes nur gezählt. Ausgabe am Ende: Callbacks, zu langsame Callbacks, CPU-Last (Mittel, 99,9 %, Spitze), aufgenommene und verlorene Samples, `BESTANDEN` oder `NICHT BESTANDEN`. Im normalen Testlauf ist der Dauertest nicht dabei.

Ergebnis in der Cloud (12.12.2026, Debug-Build, ohne Gerät, `--speed 0`, 30 Minuten): 675 000 Callbacks, keiner zu langsam; CPU-Last Mittel 0,8 %, 99,9 % 2,0 %, Spitze 77,6 % (ein Ausreißer von 2,1 ms, wohl vom geteilten Cloud-Rechner); 86 400 000 Samples je Kanal aufgenommen, 0 verloren, BESTANDEN.

## D2 Linux, Steinberg UR44C, JACK

| Nr. | Schritt | Erwartet | Ergebnis |
| --- | --- | --- | --- |
| 2.1 | Audio-Einstellungen: JACK, 48 kHz, Buffer 128. Andere Audio-Programme schließen | Statusleiste zeigt JACK, Buffer 128 (2,7 ms), `XRuns: 0` | |
| 2.2 | 4 frühere Stimmen anlegen (je ein Take von einigen Minuten, z. B. importiert über Datei → Audio als neue Stimme), Klick an | Wiedergabe ohne Knackser, CPU-Anzeige deutlich unter 50 % | CPU ___ % (Spitze ___ %) |
| 2.3 | 4 weitere Stimmen mit je DI und bearbeitetem Eingang scharf schalten (R). Hat das Interface weniger als 8 Eingänge, so viele Stimmen wie möglich und die Zahl notieren | Pegel bewegen sich auf allen Eingängen | ___ Stimmen, ___ Kanäle |
| 2.4 | Aufnahme starten und 30 Minuten laufen lassen, dabei normal weiterarbeiten (Fenster wechseln, Noten ansehen) | Statusleiste zeigt `XRuns seit Aufnahmestart: 0` und keine zu langsamen Callbacks | XRuns ___, zu langsam ___ |
| 2.5 | Aufnahme stoppen | Takes aller Stimmen 30 Minuten lang, keine Lücken in der Wellenform, Notenerkennung startet | |
| 2.6 | Wie 2.4 mit ALSA statt JACK (hw-Gerät des UR44C, Buffer 128) | ALSA zählt keine XRuns; zu langsame Callbacks bleiben 0 | zu langsam ___ |

## D3 Windows 11, SSL 12, ASIO

| Nr. | Schritt | Erwartet | Ergebnis |
| --- | --- | --- | --- |
| 3.1 | ASIO-Treiber des SSL 12, 48 kHz, Buffer 128 | Statusleiste zeigt ASIO, `XRuns: 0` | |
| 3.2 | Wie D2 2.2 bis 2.5, mit den Eingängen des SSL 12 (über die DI-Box gesplittet) | `XRuns seit Aufnahmestart: 0`, keine zu langsamen Callbacks | XRuns ___, zu langsam ___, CPU ___ % (Spitze ___ %) |
| 3.3 | Optional: mit einem Amp-Plugin (FX) auf jeder bearbeiteten Spur wiederholen | wie 3.2; die CPU-Anzeige zeigt, wie viel Luft bleibt | CPU ___ % (Spitze ___ %) |

**Befunde:** Je Aussetzer-Problem ein GitHub-Issue mit Nummer des Schritts (z. B. „D2.4: …“), Interface, Treiber, Buffer, Screenshot der Statusleiste und was zum Zeitpunkt des Aussetzers passiert ist.
