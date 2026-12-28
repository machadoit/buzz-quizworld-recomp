"""Desktop voice picker. The child narrator process and game share a session."""

import argparse
import json
import subprocess
import sys
import tempfile
import tkinter as tk
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tkinter import messagebox, ttk

import narrator_piper as voices


def picker(game, directory, cache):
    root = tk.Tk()
    root.title("Buzz!  ·  Piper")
    root.resizable(False, False)
    root.configure(background="#132342")
    saved = directory / "preferences.json"
    try:
        prefs = json.loads(saved.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        prefs = {}
    detected = voices.detected(game)
    polish = (detected or "").startswith("pl")

    def t(en, pl):
        return pl if polish else en

    auto = t("Game language", "Język gry")
    labels = {v: k for k, v in sorted(voices.NAMES.items(), key=lambda item: item[1])}
    if detected:
        auto += f" ({detected})"
        labels = {auto: detected, **labels}
    lang = tk.StringVar(
        value=next(
            (k for k, v in labels.items() if v == prefs.get("language")),
            auto if detected else "English",
        )
    )
    voice = tk.StringVar()
    speaker = tk.StringVar()
    speed = tk.StringVar(value=str(prefs.get("speed", 1.0)))
    volume = tk.IntVar(value=prefs.get("volume", 90))
    status = tk.StringVar()
    pool = ThreadPoolExecutor(1)
    selected = []
    tk.Label(
        root,
        text=t("Question narrator", "Lektor pytań"),
        bg="#132342",
        fg="white",
        font=("Segoe UI", 18, "bold"),
        anchor="w",
    ).pack(fill="x", padx=22, pady=(18, 2))
    tk.Label(
        root,
        text="PIPER    /    CPU    /    OFFLINE",
        bg="#132342",
        fg="#72dcd4",
        font=("Segoe UI", 9, "bold"),
        anchor="w",
    ).pack(fill="x", padx=24, pady=(0, 16))
    panel = ttk.Frame(root, padding=22)
    panel.pack(fill="both")

    def combo(row, title, var, values):
        ttk.Label(panel, text=title).grid(row=row, column=0, sticky="w", padx=(0, 16))
        box = ttk.Combobox(
            panel, width=34, textvariable=var, values=values, state="readonly"
        )
        box.grid(row=row, column=1, sticky="ew", pady=6)
        return box

    languages = combo(0, t("Language", "Język"), lang, list(labels))
    models = combo(1, t("Voice", "Głos"), voice, [])
    people = combo(2, t("Speaker", "Mówca"), speaker, [])
    rates = combo(3, t("Speed", "Tempo"), speed, [str(i / 10) for i in range(5, 21)])
    ttk.Label(panel, text=t("Volume", "Głośność")).grid(row=4, column=0, sticky="w")
    slider = tk.Scale(
        panel,
        variable=volume,
        from_=0,
        to=100,
        orient="horizontal",
        resolution=5,
        highlightthickness=0,
    )
    slider.grid(row=4, column=1, sticky="ew")
    toolbar = ttk.Frame(panel)
    toolbar.grid(row=5, columnspan=2, sticky="ew", pady=(14, 4))
    ttk.Label(panel, textvariable=status, wraplength=365).grid(
        row=6, columnspan=2, sticky="w", pady=8
    )

    def refresh_voice(*_):
        key = voice.get()
        ready = key in voices.installed(directory)
        meta = voices.catalog(directory).get(key, {})
        if ready:
            meta = json.loads(
                (directory / (key + ".onnx.json")).read_text(encoding="utf-8")
            )
        names = {v: k for k, v in meta.get("speaker_id_map", {}).items()}
        options = [
            f"{i}  {names.get(i, '')}".strip()
            for i in range(int(meta.get("num_speakers", 1)))
        ]
        people.configure(values=options)
        idx = prefs.get("speaker", 0) if key == prefs.get("voice") else 0
        people.current(idx if 0 <= idx < len(options) else 0)
        people.configure(state="readonly" if len(options) > 1 else "disabled")
        install.configure(state="disabled" if ready else "normal")
        preview.configure(state="normal" if ready else "disabled")
        launch.configure(state="normal" if ready else "disabled")
        status.set(
            t("Installed locally", "Zainstalowano lokalnie")
            if ready
            else t(
                "Download this voice before playing.",
                "Pobierz głos przed rozpoczęciem gry.",
            )
        )

    def refresh(*_):
        loc = labels[lang.get()]
        names = voices.choices(directory, loc, True)
        models.configure(values=names)
        local = voices.choices(directory, loc)
        voice.set(
            next(
                (v for v in [voice.get(), prefs.get("voice")] if v in names),
                (local or names)[0],
            )
        )
        refresh_voice()

    def task(fn, done):
        widgets = [
            languages,
            models,
            people,
            rates,
            slider,
            install,
            preview,
            launch,
            update,
        ]
        states = [w.cget("state") for w in widgets]
        for w in widgets:
            w.configure(state="disabled")
        status.set(t("Working…", "Przetwarzanie…"))
        future = pool.submit(fn)

        def poll():
            if not future.done():
                root.after(100, poll)
                return
            for w, state in zip(widgets, states):
                w.configure(state=state)
            try:
                result = future.result()
                done(result)
            except Exception as exc:  # noqa: BLE001 - display worker failures in the picker
                status.set(
                    t(
                        "Could not complete the operation.",
                        "Nie udało się wykonać operacji.",
                    )
                )
                messagebox.showerror("Piper", getattr(exc, "stderr", None) or str(exc))

        root.after(100, poll)

    def install_voice():
        name = voice.get()
        task(lambda: voices.download(directory, name), lambda _: refresh_voice())

    def command():
        return [
            sys.executable,
            str(Path(__file__).with_name("narrator.py")),
            "--engine",
            "piper",
            "--voices-dir",
            str(directory),
            "--voice",
            voice.get(),
            "--speaker",
            str(people.current()),
            "--language",
            labels[lang.get()],
            "--speed",
            speed.get(),
            "--volume",
            str(volume.get()),
            "--cache",
            str(cache),
        ]

    def test():
        cmd = command()

        def listen():
            with tempfile.TemporaryDirectory() as tmp:
                sample = Path(tmp) / "test.wav"
                subprocess.run(
                    [*cmd, "--sample", str(sample)],
                    capture_output=True,
                    check=True,
                    text=True,
                    encoding="utf-8",
                    errors="replace",
                )
                if sys.platform == "win32":
                    import winsound

                    winsound.PlaySound(
                        str(sample), winsound.SND_FILENAME | winsound.SND_NODEFAULT
                    )
                else:
                    subprocess.run(
                        [
                            "afplay" if sys.platform == "darwin" else "aplay",
                            str(sample),
                        ],
                        check=True,
                    )

        task(listen, lambda _: status.set(t("Preview complete", "Odsłuch zakończony")))

    def start():
        directory.mkdir(parents=True, exist_ok=True)
        saved.write_text(
            json.dumps(
                {
                    "language": None if lang.get() == auto else labels[lang.get()],
                    "voice": voice.get(),
                    "speaker": people.current(),
                    "speed": float(speed.get()),
                    "volume": volume.get(),
                }
            ),
            encoding="utf-8",
        )
        selected.extend([*command(), "--game", str(game)])
        root.destroy()

    update = ttk.Button(
        toolbar,
        text=t("Refresh catalog", "Odśwież katalog"),
        command=lambda: task(
            lambda: voices.catalog(directory, True), lambda _: refresh()
        ),
    )
    install = ttk.Button(toolbar, text=t("Download", "Pobierz"), command=install_voice)
    preview = ttk.Button(toolbar, text=t("Preview", "Odsłuchaj"), command=test)
    for w in (update, install, preview):
        w.pack(side="left", padx=(0, 6))
    launch = ttk.Button(panel, text=t("Save and play", "Zapisz i graj"), command=start)
    launch.grid(row=7, columnspan=2, sticky="ew", ipady=6, pady=(5, 0))
    languages.bind("<<ComboboxSelected>>", refresh)
    models.bind("<<ComboboxSelected>>", refresh_voice)
    refresh()
    root.mainloop()
    pool.shutdown(wait=False, cancel_futures=True)
    return selected


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--game", type=Path, required=True)
    parser.add_argument("--voices-dir", type=Path, default=voices.HOME / "voices")
    parser.add_argument(
        "--cache", type=Path, default=Path.home() / ".cache/buzz-narrator"
    )
    args = parser.parse_args()
    command = picker(
        args.game.resolve(), args.voices_dir.resolve(), args.cache.resolve()
    )
    if command:
        sys.exit(subprocess.call(command))
