"""Long-lived local question narrator. Run with --benchmark to time a model."""

import argparse
import hashlib
import json
import os
import shutil
import statistics
import subprocess
import sys
import tempfile
import time
import traceback
import wave
import zipfile
from pathlib import Path

import narrator_piper as piper


def system_voice(language):
    def speak(text):
        with tempfile.TemporaryDirectory() as folder:
            wav = Path(folder) / "voice.wav"
            if sys.platform == "win32":
                script = """
                $ErrorActionPreference = 'Stop'
                Add-Type -AssemblyName System.Speech
                $s = New-Object System.Speech.Synthesis.SpeechSynthesizer
                $voice = $s.GetInstalledVoices() | Where-Object {
                    $_.Enabled -and $_.VoiceInfo.Culture.TwoLetterISOLanguageName -eq $env:VOICE_LANGUAGE
                } | Select-Object -First 1
                if (!$voice) { throw 'No system voice for requested language' }
                $s.SelectVoice($voice.VoiceInfo.Name)
                $f = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(48000, 16, 1)
                $s.SetOutputToWaveFile($env:VOICE_WAV, $f)
                $s.Speak($env:VOICE_TEXT)
                $s.Dispose()
                """
                subprocess.run(
                    [
                        "powershell.exe",
                        "-NoProfile",
                        "-NonInteractive",
                        "-Command",
                        script,
                    ],
                    env=dict(
                        os.environ,
                        VOICE_LANGUAGE=language,
                        VOICE_TEXT=text,
                        VOICE_WAV=str(wav),
                    ),
                    check=True,
                    timeout=20,
                )
            else:
                subprocess.run(
                    ["espeak-ng", "-v", language, "-w", str(wav), "--stdin"],
                    input=text.encode(),
                    check=True,
                    timeout=20,
                )
            with wave.open(str(wav)) as f:
                if f.getnchannels() != 1 or f.getsampwidth() != 2:
                    raise ValueError("Expected 16-bit mono audio")
                return f.readframes(f.getnframes()), f.getframerate()

    return speak


def load(args):
    if args.engine == "piper":
        return piper.load_piper(args.model, args.speaker, args.speed)
    if args.engine == "system":
        return system_voice(args.language)
    if args.engine == "toolkit":
        if not args.toolkit or not args.reference:
            raise ValueError("BuzzToolkit requires --toolkit and --reference")
        sys.path.insert(0, str(args.toolkit.resolve()))
        # Studio's resources also contain omnivoice.py; only add this path
        # in the Toolkit process to avoid shadowing the OmniVoice package.
        sys.path.insert(
            0, str(Path(__file__).resolve().parents[1] / "studio/resources")
        )
        import host_voice_bridge as bridge

        model, _, clone = bridge._load_cloner(
            str(args.model or ""),
            str(args.reference),
            args.language,
            args.device,
            False,
            0.5,
        )
        options = {"exaggeration": 0.5, "cfg": 0.5, "temperature": 0.8, "seed": 1234}
        return lambda text: (clone.generate(model, text, options, take=0), model.sr)
    import omnivoice as omni
    import torch
    from huggingface_hub import snapshot_download

    path = snapshot_download(
        "k2-fsa/OmniVoice",
        revision="3fc979d1cd72492cd679c5ac2611e0d7ac047ba1",
        local_files_only=True,
    )
    device = args.device
    if device == "auto":
        device = "cuda" if torch.cuda.is_available() else "cpu"
    model = omni.OmniVoice.from_pretrained(
        path,
        device_map=device,
        dtype=torch.float16 if device == "cuda" else torch.float32,
    )
    opts = {}
    if args.reference:
        opts["voice_clone_prompt"] = model.create_voice_clone_prompt(
            ref_audio=str(args.reference), ref_text=args.transcript
        )

    @torch.inference_mode()
    def speak(text):
        return model.generate(text=text, language=args.language, **opts)[
            0
        ], model.sampling_rate

    return speak


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--engine", choices=["omni", "toolkit", "system", "piper"], default="omni"
    )
    parser.add_argument("--device", choices=["cpu", "cuda", "auto"], default="auto")
    parser.add_argument("--language", default="auto")
    parser.add_argument("--voice")
    parser.add_argument("--voices-dir", type=Path, default=piper.HOME / "voices")
    parser.add_argument("--download", action="store_true")
    parser.add_argument("--list-voices", action="store_true")
    parser.add_argument("--speaker", type=int, default=0)
    parser.add_argument("--speed", type=float, default=1.0)
    parser.add_argument(
        "--volume", type=int, choices=range(101), metavar="0..100", default=100
    )
    parser.add_argument("--sample", type=Path)
    parser.add_argument("--reference", type=Path)
    parser.add_argument("--transcript")
    parser.add_argument("--toolkit", type=Path)
    parser.add_argument("--model", type=Path)
    parser.add_argument("--benchmark", action="store_true")
    parser.add_argument(
        "--cached-only",
        action="store_true",
        help="Play prepared questions without loading a model",
    )
    parser.add_argument("--game", type=Path, help="Prepared game executable")
    parser.add_argument("--prepare", type=Path, help="Warm cache from Studio JSON")
    parser.add_argument(
        "--cache", type=Path, default=Path.home() / ".cache" / "buzz-narrator"
    )
    args = parser.parse_args()
    if args.engine != "piper" and (args.download or args.list_voices or args.voice):
        parser.error("Use --engine piper for voice management")
    piper.configure(args, parser)
    if args.list_voices or (
        args.download
        and not (args.benchmark or args.game or args.prepare or args.sample)
    ):
        return
    if not (args.benchmark or args.game or args.prepare or args.sample):
        parser.error("Choose --game, --benchmark or --prepare")
    if args.cached_only and (args.benchmark or args.prepare or args.sample):
        parser.error("--cached-only is for playback")
    if args.engine == "omni" and not args.cached_only:
        base = Path(os.environ.get("LOCALAPPDATA", Path.home() / ".local/share"))
        config = base / "BuzzRecomp/QuestionStudio/omnivoice/runtime.json"
        if config.is_file():
            runtime = json.loads(config.read_text(encoding="utf-8-sig"))
            python = Path(runtime["python"])
            if (
                python.is_file()
                and not os.environ.get("BUZZ_NARRATOR_CHILD")
                and python.absolute() != Path(sys.executable).absolute()
            ):
                sys.exit(
                    subprocess.call(
                        [str(python), *sys.argv],
                        env=dict(os.environ, BUZZ_NARRATOR_CHILD="1"),
                    )
                )
            if args.device == "auto" and runtime.get("backend") == "cpu":
                args.device = "cpu"
    start = time.perf_counter()
    speak = None if args.cached_only else load(args)
    print("load", round(time.perf_counter() - start, 3), flush=True)
    if args.benchmark:
        elapsed = []
        for line in piper.PROMPTS[args.language]:
            t = time.perf_counter()
            audio, rate = speak(line)
            elapsed.append(time.perf_counter() - t)
            torch = sys.modules.get("torch")
            print(
                json.dumps(
                    {
                        "seconds": elapsed[-1],
                        "audio": len(audio)
                        / rate
                        / (2 if isinstance(audio, bytes) else 1),
                        "peak_mib": torch.cuda.max_memory_allocated() / 2**20
                        if torch and torch.cuda.is_available()
                        else 0,
                    }
                ),
                flush=True,
            )
        print("warm mean", statistics.mean(elapsed[1:]))
    if not args.prepare and not args.game and not args.sample:
        return
    render = renderer(args, speak)
    if args.sample:
        clip = render(piper.PROMPTS[args.language][0])
        with wave.open(str(args.sample), "wb") as wav:
            wav.setparams((1, 2, 48000, 0, "NONE", "NONE"))
            import array

            samples = array.array("h", clip.read_bytes())
            wav.writeframes(
                array.array(
                    "h", (int(s * args.volume / 100) for s in samples)
                ).tobytes()
            )
        trim(args.cache)
    if args.prepare:
        data = json.loads(args.prepare.read_text(encoding="utf-8-sig"))
        for q in data if isinstance(data, list) else data["questions"]:
            if not q.get("speech") and q.get("question"):
                render(q["question"], q.get("tts_text"))
        trim(args.cache)
    if args.game:
        os.environ["BUZZ_NARRATOR_VOLUME"] = str(args.volume)
        play(args.game.resolve(), render)
        trim(args.cache)


def renderer(args, speak):
    args.cache.mkdir(parents=True, exist_ok=True)
    profile = [
        args.engine,
        args.language,
        str(args.toolkit),
        str(args.model),
        args.transcript,
    ]
    if args.engine == "piper":
        profile.extend(
            [
                args.speaker,
                args.speed,
                args.model.stat().st_mtime_ns,
                Path(str(args.model) + ".json").stat().st_mtime_ns,
            ]
        )
    if args.reference:
        profile.append(hashlib.sha256(args.reference.read_bytes()).hexdigest())

    def render(text, spoken=None):
        text = " ".join(text.split())
        if not text or len(text) > 512 or "\0" in text:
            raise ValueError("Empty or oversized question")
        key = hashlib.sha256(json.dumps([profile, text]).encode()).hexdigest()
        path = args.cache / (key + ".pcm")
        if (
            not spoken
            and path.exists()
            and 0 < path.stat().st_size <= 2880000
            and path.stat().st_size % 2 == 0
        ):
            path.touch()
            return path
        if speak is None:
            return None
        if spoken and (
            not isinstance(spoken, str) or len(spoken) > 512 or "\0" in spoken
        ):
            raise ValueError("Invalid speech override")
        audio, rate = speak(spoken or text)
        if isinstance(audio, bytes):
            if rate != 48000:
                import array

                values = array.array("h", audio)
                audio = array.array(
                    "h",
                    (
                        values[i * rate // 48000]
                        for i in range(len(values) * 48000 // rate)
                    ),
                ).tobytes()
        else:
            import numpy as np

            signal = np.asarray(audio).reshape(-1)
            if rate != 48000:
                signal = np.interp(
                    np.arange(0, len(signal), rate / 48000),
                    np.arange(len(signal)),
                    signal,
                )
            audio = (np.clip(signal, -1, 1) * 32767).astype("<i2").tobytes()
        if not 0 < len(audio) <= 2880000 or len(audio) % 2:
            raise ValueError("Invalid or oversized audio")
        with tempfile.NamedTemporaryFile(dir=args.cache, delete=False) as tmp:
            tmp.write(audio)
        Path(tmp.name).replace(path)
        return path

    return render


def trim(cache):
    total = 0
    for p in sorted(
        cache.glob("?" * 64 + ".pcm"), key=lambda p: p.stat().st_mtime, reverse=True
    ):
        if any(c not in "0123456789abcdef" for c in p.stem):
            continue
        total += p.stat().st_size
        if total > 1024**3:
            p.unlink(missing_ok=True)


def silent_ids(game):
    """Recognize Studio's dedicated silent copies by their complete RSF content."""
    header = bytes.fromhex(
        "05000101bb80000100001be800001be80000009800001be80000000000000000"
    )
    silence = header + (b"\xa0" + bytes(151)) * 47
    packs = game.parent / "runtime/dev_hdd0/game"
    silent = set()
    recorded = set()
    for path in packs.glob("*/USRDIR/PACK*/*.[eE][dD][aA][tT]"):
        try:
            with zipfile.ZipFile(path) as archive:
                for item in archive.infolist():
                    if "/SPEECH/QUESTIONS/ONDEMAND/" not in item.filename.upper():
                        continue
                    key = Path(item.filename).stem
                    if len(key) != 10 or not key.isdecimal() or key.endswith("00000"):
                        continue
                    if item.file_size == len(silence) and archive.read(item) == silence:
                        silent.add(key)
                    else:
                        recorded.add(key)
        except (OSError, ValueError, RuntimeError, zipfile.BadZipFile):
            continue
    # A translated pack may use the same ID for recorded speech.
    return silent - recorded


def serve(root, render, running):
    while running():
        time.sleep(0.025)
        try:
            (root / "question").replace(root / "reading")
        except FileNotFoundError:
            continue
        try:
            serial, text = (root / "reading").read_bytes().split(b"\n", 1)
            if not serial.isdigit():
                continue
            audio = render(text.decode("utf-8"))
            if audio is None:
                continue
            for old in root.glob("*.pcm"):
                try:
                    old.unlink(missing_ok=True)
                except PermissionError:
                    pass  # The mixer worker may still be reading it on Windows.
            shutil.copyfile(audio, root / "reply")
            (root / "reply").replace(root / (serial.decode() + ".pcm"))
        except Exception:  # noqa: BLE001 - a failed provider must not end the game
            traceback.print_exc()


def play(game, render):
    with tempfile.TemporaryDirectory(prefix="buzz-voice-") as folder:
        root = Path(folder)
        (root / "silent.txt").write_text(
            "\n".join(sorted(silent_ids(game))), encoding="ascii"
        )
        with subprocess.Popen(
            [str(game)], cwd=game.parent, env=dict(os.environ, BUZZ_NARRATOR_DIR=folder)
        ) as proc:
            serve(root, render, lambda: proc.poll() is None)
            if proc.returncode:
                raise SystemExit(proc.returncode)


if __name__ == "__main__":
    main()
