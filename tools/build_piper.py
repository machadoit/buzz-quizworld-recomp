"""Build the standalone desktop narrator in a clean Python 3.12 environment."""

import os
import shutil
import subprocess
import sys
import tempfile
from importlib.metadata import PackageNotFoundError, distribution
from pathlib import Path


def notices(destination):
    for name in (
        "piper-tts",
        "onnxruntime",
        "numpy",
        "certifi",
        "pyinstaller",
        "protobuf",
        "packaging",
        "flatbuffers",
    ):
        try:
            package = distribution(name)
        except PackageNotFoundError:
            if name in ("flatbuffers", "protobuf", "packaging"):
                continue  # Transitive dependencies vary between runtime wheels.
            raise
        for file in package.files or ():
            if file.name.lower().startswith(
                ("copying", "license", "thirdpartynotices")
            ):
                target = destination / name / file.name
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(package.locate_file(file), target)


def build(destination):
    tools = Path(__file__).resolve().parent
    with tempfile.TemporaryDirectory() as work:
        subprocess.run(
            [
                sys.executable,
                "-m",
                "PyInstaller",
                "--onefile",
                "--noconfirm",
                "--name",
                "BuzzNarrator",
                "--distpath",
                destination.resolve(),
                "--collect-all",
                "piper_tts",
                "--collect-all",
                "onnxruntime",
                "--collect-data",
                "certifi",
                "--exclude-module",
                "torch",
                "--exclude-module",
                "omnivoice",
                "--exclude-module",
                "huggingface_hub",
                "--add-data",
                f"{tools / 'piper_models.json'}:.",
                tools / "piper_service.py",
            ],
            cwd=work,
            check=True,
        )
    binary = destination / ("BuzzNarrator.exe" if os.name == "nt" else "BuzzNarrator")
    subprocess.run([binary.resolve(), "--self-test"], check=True)
    notices(destination / "licenses/BuzzNarrator")


if __name__ == "__main__":
    build(Path(sys.argv[1]))
