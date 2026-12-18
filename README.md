# PulseScope

PulseScope ist ein VST3-Effekt-Plugin für FL Studio, das dein Audio in ein reaktives Neon-Visual verwandelt und daraus direkt ein MP4-Video exportiert.

## Was das Plugin macht

- **Live-Visualisierung**: Spektrum-Ring mit 96 Bändern, Oszilloskop-Kreis, Bass-Impuls, Beat-Schockwellen, Funken und Sternenstaub. Alles reagiert auf das Audiosignal auf dem Mixer-Insert.
- **Aufnahme**: Ein Klick auf „Aufnahme“ nimmt das Audio auf, das durch den Plugin-Slot läuft – maximal 2 Minuten (bei 48 kHz; bei höheren Sampleraten entsprechend kürzer).
- **Video-Export**: Exportiert die gesamte Aufnahme oder die letzten 15, 30 bzw. 60 Sekunden als MP4 mit 1920 × 1080 Pixeln und 30 Bildern pro Sekunde (H.264 + AAC, 192 kbit/s).
- **Audio bleibt unverändert**: Das Plugin ist ein Effekt und gibt das Eingangssignal unverändert wieder. Du kannst es also auf einem Insert liegen lassen, ohne deinen Mix zu verändern.
- **Eine Oberfläche für Live und Export**: Die Vorschau und das fertige Video werden von derselben Engine gerendert. Das Video sieht genauso aus wie die Vorschau, nur in voller Auflösung.

## So benutzt du es in FL Studio

1. Installiere das Plugin (siehe unten) und starte FL Studio neu.
2. Lege PulseScope als **VST3-Effekt** auf einen Mixer-Insert, auf dem dein Song zu hören ist (z. B. der Master-Insert).
3. Öffne das Plugin-Fenster.
4. Klicke auf **Aufnahme** und starte dann die Wiedergabe in FL Studio.
5. Klicke auf **Stopp**, wenn die gewünschte Stelle durchgelaufen ist.
6. Wähle mit **Länge** die gesamte Aufnahme oder die letzten 15, 30 bzw. 60 Sekunden.
7. Klicke auf **Video exportieren**, wähle einen Dateinamen und warte, bis der Fortschrittsbalken 100 % erreicht.

Der Export läuft im Hintergrund. Du kannst währenddessen in FL Studio weiterarbeiten. Schließe das Plugin-Fenster aber nicht, während der Export läuft.

### Tipps

- Nimm lieber etwas mehr auf als zu wenig. Die Längenauswahl schneidet am Ende automatisch die letzten Sekunden heraus.
- Der Bass-Impuls (Kick) muss deutlich im Signal sein, damit Schockwellen und Funken ausgelöst werden. Auf dem Master-Insert funktioniert das meist am besten.
- Ist das Signal zu leise, werden die Balken kleiner. Drehe dann die Lautstärke des Mixer-Inserts etwas höher, bevor du aufnimmst.

## PulseScope für Android

Für das Handy gibt es PulseScope als eigene Android-App (ab Android 8.0). Sie zeigt dasselbe Neon-Visual wie das Plugin und reagiert auf zwei Quellen:

- **Mikrofon**: Das Visual reagiert auf das, was das Handy hört (z. B. Musik von einer Box). Tippe auf **Mikrofon** und erlaube den Zugriff.
- **Musik öffnen**: Wähle eine Audiodatei vom Handy (MP3, AAC, FLAC, WAV, OGG …). Die App spielt den Song ab, und das Visual reagiert direkt auf die Musik. Mit **Pause**, **Weiter** und **Schließen** steuerst du die Wiedergabe.
- **Aufnahme und Video-Export**: Tippe auf **Aufnahme**, während das Mikrofon oder ein Song läuft. Danach tippst du auf **Video exportieren**. Die App rendert die Aufnahme mit dem Visual und speichert sie als MP4. Das geht ohne FFmpeg, weil die App die eingebauten Video- und Audio-Encoder von Android nutzt (H.264 und AAC, 1280 × 720 Pixel, 30 Bilder pro Sekunde). Die Aufnahme ist auf 2 Minuten begrenzt. Der Export läuft im Hintergrund; lass die App dabei geöffnet. Das Video landet unter **Filme/PulseScope** und erscheint in der Galerie (ab Android 10); auf älteren Versionen liegt es im Ordner `Android/data/com.pulsescope.visualizer/files/Movies`.

### APK installieren

1. Lade im Reiter **Releases** die Datei `PulseScope-Android-1.1.0.apk` herunter (falls nicht vorhanden: Tab **Actions** → Workflow **Build PulseScope Android** → Artifact **PulseScope-Android-APK**).
2. Öffne die APK auf dem Handy. Erlaube bei Nachfrage „Unbekannte Apps installieren“ für den Dateimanager bzw. Browser.
3. Installiere die App und öffne **PulseScope**.

Hinweis: Die APK ist mit einem Debug-Schlüssel signiert. Für den täglichen Gebrauch reicht das; für eine Veröffentlichung im Play Store bräuchte man einen eigenen Release-Schlüssel.

Der Video-Export der Android-App braucht kein FFmpeg und keine Zusatz-Apps. Auf dem Desktop exportiert das Plugin weiterhin über FFmpeg in 1920 × 1080; auf dem Handy sind es 1280 × 720.

### App selbst bauen

Voraussetzungen: JDK 17, Android SDK (Plattform 34, Build-Tools 34.0.0) und Gradle 8.7 oder neuer.

```bash
cd android
gradle :app:assembleRelease :app:testReleaseUnitTest
```

Die APK liegt danach unter `android/app/build/outputs/apk/release/app-release.apk`. Der GitHub-Actions-Workflow **Build PulseScope Android** baut sie bei jedem Push automatisch und legt sie als Artifact `PulseScope-Android-APK` ab.

## FFmpeg installieren

Für den MP4-Export braucht PulseScope **FFmpeg**. Das Plugin sucht FFmpeg in dieser Reihenfolge:

1. Umgebungsvariable `PULSESCOPE_FFMPEG` (voller Pfad zur `ffmpeg.exe` bzw. `ffmpeg`)
2. `PATH`
3. Typische Installationsordner, z. B. `%LOCALAPPDATA%\Microsoft\WinGet\Links\ffmpeg.exe` unter Windows, `/opt/homebrew/bin/ffmpeg` unter macOS

**Windows (PowerShell oder Eingabeaufforderung):**

```powershell
winget install Gyan.FFmpeg
```

Danach FL Studio neu starten. Oben rechts im Plugin sollte **FFMPEG BEREIT** stehen. Steht dort **FFMPEG FEHLT**, lege `ffmpeg.exe` in den FL-Studio-Ordner oder setze die Umgebungsvariable `PULSESCOPE_FFMPEG`.

**macOS:**

```bash
brew install ffmpeg
```

**Linux (nur für Tests, FL Studio läuft nicht unter Linux):**

```bash
sudo apt install ffmpeg
```

## Installation des Plugins

Das Projekt enthält einen GitHub-Actions-Workflow, der bei jedem Push automatisch fertige VST3-Pakete für Windows, macOS und Linux baut.

### Variante A: Fertiges Windows-VST3

1. Lade im Reiter **Releases** das Paket `PulseScope-Windows-VST3.zip` herunter (falls noch nicht vorhanden: Tab **Actions** → neuester grüner Lauf → Artifact **PulseScope-Windows-VST3**).
2. Entpacke das Paket.
3. Kopiere den Ordner `PulseScope.vst3` nach `C:\Program Files\Common Files\VST3\`.
4. Starte FL Studio neu und lasse die Plugin-Suche laufen (Options → Manage plugins → Find more plugins).

### Variante B: Selbst bauen (Windows)

Voraussetzungen:

- Visual Studio 2022 mit „Desktop development with C++“
- CMake 3.22 oder neuer
- Internetverbindung beim ersten Build (CMake lädt JUCE 8.0.9 und die Schriftarten automatisch)

```powershell
.\scripts\build-windows.bat
```

Das fertige Plugin liegt danach unter `build-windows\PulseScope_artefacts\Release\VST3\PulseScope.vst3`. Kopiere den Ordner nach `C:\Program Files\Common Files\VST3\`.

Manuell geht es genauso:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```

### Variante C: Selbst bauen (macOS / Linux)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Unter Linux werden folgende Pakete benötigt:

```bash
sudo apt install build-essential cmake libasound2-dev libfreetype-dev libfontconfig-dev \
  libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev libxrender-dev \
  libxfixes-dev libxcomposite-dev libxi-dev libgl1-mesa-dev
```

Das fertige VST3 liegt unter `build/PulseScope_artefacts/Release/VST3/PulseScope.vst3` (Linux/macOS mit `-DCMAKE_BUILD_TYPE=Release`). Bei Windows mit Visual Studio kann der Zwischenordner je nach Generator auch `build/PulseScope_artefacts/VST3/PulseScope.vst3` heißen.

**Hinweis:** FL Studio läuft nur unter Windows und macOS. Das Linux-VST3 ist dafür gedacht, den Code zu testen und die Export-Pipeline zu prüfen; in FL Studio lässt es sich nicht laden.

## Export ohne FL Studio testen (Demo-Renderer)

Mit der CMake-Option `PULSESCOPE_BUILD_DEMO=ON` wird zusätzlich das Kommandozeilenprogramm `PulseScopeDemo` gebaut. Es synthetisiert einen kurzen elektronischen Track und rendert ihn mit derselben Engine und demselben FFmpeg-Export wie das Plugin.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPULSESCOPE_BUILD_DEMO=ON
cmake --build build --parallel
./build/PulseScopeDemo_artefacts/Release/PulseScopeDemo demo/PulseScope_Demo.mp4 15
```

Auf Windows heißt die erzeugte Datei `build\PulseScopeDemo_artefacts\Release\PulseScopeDemo.exe`.

## Technische Details

- **Format:** VST3-Effekt (Stereo oder Mono, Ein- und Ausgang gleich), keine MIDI-Funktionen, kein eigener Parameter
- **Aufnahme:** bis zu 120 Sekunden, maximal 12 Mio. Frames (ca. 96 MB Stereo-Puffer); die Aufnahme stoppt automatisch am Limit
- **Export:** 1920 × 1080, 30 fps, H.264 High Profile, yuv420p, CRF 18, Preset `fast`, AAC 192 kbit/s, `faststart` für Web-Wiedergabe
- **Encoder:** FFmpeg wird als Kindprozess gestartet; die Rohbilder werden über eine Pipe gestreamt, das Audio als temporäre WAV-Datei übergeben
- **Threading:** Der Audio-Thread schreibt in einen Lock-freien Ringpuffer für die Vorschau und versucht für die Aufnahme nur einen nicht-blockierenden Lock. Schlägt der fehl, wird nur dieser Block nicht aufgenommen – das durchlaufende Audio ist nie betroffen.
- **Vorschau und Export** nutzen getrennte Instanzen von `AudioAnalyzer` und `VisualEngine`. Der Export ist deterministisch: gleiche Aufnahme, gleiche Länge, gleiches Video.

## Projektstruktur

```
src/AudioAnalyzer.*    FFT, Log-Bänder, Bass/Mitte/Höhen, Beat-Erkennung, Wellenform
src/VisualEngine.*     Szenen-Renderer (Hintergrund, Sterne, Schockwellen, Spektrum, Oszilloskop, Kern, Funken)
src/PipeProcess.*      Kindprozess mit stdin-Pipe (POSIX und Windows)
src/VideoExport.*      WAV schreiben, Frames rendern, FFmpeg ansteuern, MP4 prüfen
src/VideoExporter.*    Hintergrund-Thread für den Export im Plugin
src/PluginProcessor.*  VST3-Prozessor, Aufnahme-Puffer, Live-Ringpuffer
src/PluginEditor.*     Oberfläche mit Vorschau und Steuerung
src/UiFonts.h          Eingebettete Schrift Chakra Petch
tools/HeadlessDemo.cpp Demo-Renderer ohne DAW (Synthese in tools/DemoSynth.h)
android/               Android-App (Kotlin): Visual-Engine, Audio-Analyse, Mikrofon, Datei-Wiedergabe, Aufnahme und MP4-Export
android/app/src/test/  JVM-Unit-Tests für die Audio-Analyse
.github/workflows/     Automatischer Build für Windows, macOS, Linux und Android
```

## Lizenzen

- Die UI-Schrift **Chakra Petch** steht unter der SIL Open Font License 1.1 (`assets/fonts/OFL.txt`). CMake lädt die Schriftdateien bei Bedarf aus dem Repository `google/fonts`.
- **JUCE 8** unterliegt der AGPLv3 (oder einer kommerziellen JUCE-Lizenz). Wer das Plugin öffentlich verbreitet, sollte die passende Lizenz beachten.
- **FFmpeg** wird nicht mitgeliefert und unterliegt seiner eigenen Lizenz (LGPL/GPL, je nach Build).
