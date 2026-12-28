# Dynamic question narration

## Desktop game menu

BuzzSetup packages for Windows, Linux (including Steam Deck) and the macOS
ARM64 preview include BuzzNarrator. Prepare or rebuild the game with the
updated installer. It places the helper beside the game executable.
No separate Python installation or voice model is required during setup.
See [Android limitations](../android/README.md#current-android-limitations).

**Esc / Start → General → Question Narrator** starts off every session.
Enabling it starts a helper that reads PreviousLanguage.txt and checks
for an installed voice in the matching language. For a missing default voice
the game shows the language, voice and size. Cancel is selected initially.
Download and Enable fetches the two files from a pinned Hugging Face
revision, verifies their sizes and SHA-256 digests, and loads the voice.
No restart is required. Select the narrator again to stop it. Switch it off
and back on after changing the game language. Narrator Volume adjusts this
session independently of the game's master volume.

Verified voices can be reused offline across game updates. The helper
stores voices in a voices subfolder and speech clips in a cache subfolder.

| Platform | Data directory |
| --- | --- |
| Windows | `%LOCALAPPDATA%/BuzzRecomp/Narrator` |
| Linux and Steam Deck | `$XDG_DATA_HOME/BuzzRecomp/Narrator` (defaults to `~/.local/share/BuzzRecomp/Narrator`) |
| macOS | `~/Library/Application Support/BuzzRecomp/Narrator` |

A portable installation with a piper-env folder next to the game keeps
voices in the adjacent voices folder. For source builds, run
`python -m pip install -r tools/requirements-piper.txt` in a clean Python
3.12 environment, then `python tools/build_piper.py native-tools` before
preparing the game. Windows developers can also use Launch-Piper.cmd.

## Voice selection

The standalone picker uses Tk. It saves one selected voice, speaker, speed
and volume. Select Refresh catalog for additional voices. Preview uses the
first question in the selected language. Save and play and the explicit
--game CLI launch opt in to starting the session with that engine active.
A matching voice selection is reused in the desktop menu when both tools use
the same voices folder. The picker UI is Polish for Polish installations
and English elsewhere. The desktop menu follows the game language.

All 19 bank codes in [the six releases](game-import.md) map to 16 languages.
Australia uses a compatible English voice if no Australian model is installed.
The US and UK prefer their own variants. If no language has been saved yet,
select the language in the game and retry.

Piper runs as an optional external CPU process. Its
[code](https://github.com/OHF-Voice/piper1-gpl) is GPL-3.0-or-later.
[Catalog models](https://huggingface.co/rhasspy/piper-voices) have individual
model cards. Croatian uses [joehope/hr_HR-f1-medium](https://huggingface.co/joehope/hr_HR-f1-medium).
Review each model's terms before distribution. No Piper models are committed.

Run these examples from the checkout using the desired Python environment.
Adjust the game path for your build.

```powershell
python -m pip install piper-tts==1.9.2
python tools/piper_setup.py --game dist/BuzzQuizWorldRecomp.exe
python tools/narrator.py --engine piper --list-voices --language GRC
python tools/narrator.py --engine piper --language en --voice en_GB-alan-medium --download --benchmark --sample demo.wav
python tools/narrator.py --engine piper --game dist/BuzzQuizWorldRecomp.exe --download
```

Use --voices-dir for another model folder or --model for an existing ONNX
file with adjacent .onnx.json. --speaker takes the numeric index in multi-speaker
models. --speed accepts 0.5 to 2.0. --volume accepts 0 to 100. Benchmarks
without a game or voice ID require --language. The cache key separates the
model, speaker, speed and language.

## Other providers

OmniVoice uses the managed Studio runtime and locally cached model.
The automatic voice may vary between questions. Use --reference sample.wav
and --transcript with an exact transcript for a consistent permitted voice.
See [Studio setup](question-studio.md#local-voice-cloning-with-omnivoice).
The system engine uses a matching Windows SAPI voice or eSpeak NG on Linux.
BuzzToolkit requires the trusted Toolkit interpreter and installation used
in Studio. Its single-take adapter has not been validated with a local model.

```powershell
python tools/narrator.py --benchmark --device cuda --language pl
python tools/narrator.py --benchmark --device cpu --language pl
python tools/narrator.py --game dist/BuzzQuizWorldRecomp.exe
& "C:/path/to/venv/Scripts/python.exe" tools/narrator.py --engine toolkit --toolkit "C:/path/to/BuzzToolkit" --reference sample.wav --language pl --device cuda --benchmark
```

## Preparing audio

```powershell
python tools/narrator.py --prepare my-pack.buzz.json --language pl --device cpu
python tools/narrator.py --game dist/BuzzQuizWorldRecomp.exe --language pl --cached-only
```

Use the same profile and --cache directory for both commands. Studio JSON
supports tts_text pronunciation overrides. The cache matches the displayed
question after whitespace normalization. It stores raw mono PCM16 at 48 kHz.
The CLI defaults to ~/.cache/buzz-narrator. The desktop helper uses the
cache folder listed above. Keep --cache dedicated to the
narrator. The helper trims the cache to the most recently used 1 GiB after
preparation or game exit. Cache-only mode skips misses and loads no model.

## Playback scope and tests

Native UCQ questions use the active question text and skip local redraws.
The latter path has only been exercised with simulated Lua callbacks.

After the final draw, the Lua policy gets Text.DEBUGGetQuestionText for
Studio packs 101–9999 with shared silent speech ID 6PPPP00000. Dedicated
silent files are recognized by exact Studio RSF data in installed EDATs.
Conflicting dedicated IDs across translations are skipped. Playback starts
at QuestionTabSupport.PresentQuestion and stops on withdrawal, replacement
or reset. Rounds bypassing this UI may stay silent. A clip arriving more
than four seconds after presentation is cached for next time. The timer
never waits. Generation and disk access run outside the mixer.

Run python tests/test_narrator.py offline and tests/round_policies.lua
with Lua 5.1 from the repository root. Compile tests/narrator-test.cpp as
C++20 and pass the result to the CLI as --game with an explicit language.
The desktop integration test tests/narrator-control-test.cpp needs an
isolated data directory, the bundled helper beside the test executable
and a saved POL language or PS3_LANG=POL. It downloads the Polish model. BUZZ_PC_MENU_TEST=narrator
exercises the overlay without confirming the download.
