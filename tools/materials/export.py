"""Regenerate the packed tiles from original Material Maker 1.8 graphs on Linux."""
from pathlib import Path
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[2]
tiles = {"asphalt": 1024, "concrete": 512, "ceramic": 512, "timber": 512, "paint": 512}


def export(work):
    editor = shutil.which(os.getenv("MATERIAL_MAKER", "material_maker.x86_64"))
    if not editor:
        sys.exit("Set MATERIAL_MAKER to the Material Maker 1.8 executable")
    graphs = [(root / "art/materials" / f"{name}.ptex").resolve(strict=True) for name in tiles]
    command = ["stdbuf", "-oL", editor, "--verbose", "--audio-driver", "Dummy",
               "--export-material", "--target", "Godot/Godot 4 Standard",
               "--size", "0", "-o", work, *graphs]
    log = work / "export.log"
    with log.open("w") as stream, subprocess.Popen(command, stdout=stream, stderr=subprocess.STDOUT) as proc:
        # The 1.8 Linux CLI can hang at shutdown after reporting success for every graph.
        try:
            deadline = time.monotonic() + 180
            while proc.poll() is None and time.monotonic() < deadline:
                if log.read_text().splitlines().count("Done") == len(graphs):
                    break
                time.sleep(.25)
            try:
                status = proc.wait(timeout=2)
            except subprocess.TimeoutExpired:
                proc.terminate()
                status = proc.wait(timeout=5)
                if status == -signal.SIGTERM:
                    status = 0
                print("Stopped Material Maker after waiting for CLI shutdown", file=sys.stderr)
        finally:
            if proc.poll() is None:
                proc.kill()
        lines = log.read_text().splitlines()
        if (status != 0 or lines.count("Done") != len(graphs)
                or any(line.startswith(("ERROR:", "SCRIPT ERROR:")) for line in lines)
                or any(f'Files succesfully exported as "{work / name}"' not in lines for name in tiles)):
            sys.exit("\n".join(lines[-20:]) + "\nMaterial export failed")


def pack(work, name, size):
    def read(suffix):
        path = work / f"{name}_{suffix}.png"
        shape = subprocess.check_output(["magick", "identify", "-format", "%wx%h/%z", path])
        if shape != f"{size}x{size}/8".encode():
            sys.exit(f"Unexpected image dimensions or depth in {path}")
        return subprocess.check_output(["magick", path, "-depth", "8", "rgb:-"])

    tone, normal, orm = read("albedo"), read("normal"), read("orm")
    channels = (tone[::3], normal[::3], normal[1::3], orm[1::3])
    if (tone[::3] != tone[1::3] or tone[::3] != tone[2::3] or max(orm[2::3]) != 0
            or min(normal[2::3]) < 127 or any(min(c) == max(c) for c in channels)):
        sys.exit(f"Expected grayscale pigment, tangent normals and varying dielectric roughness for {name}")
    pixels = bytearray(size * size * 4)
    for i, channel in enumerate(channels):
        pixels[i::4] = channel
    subprocess.run(["magick", "-size", f"{size}x{size}", "-depth", "8", "rgba:-",
                    "-strip", f"PNG32:{work / name}.png"], input=pixels, check=True)


if __name__ == "__main__":
    if len(sys.argv) > 2:
        sys.exit("Usage: export.py [OUTPUT_DIRECTORY]")
    output = Path(sys.argv[1]) if len(sys.argv) == 2 else root / "assets/materials"
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.resolve()) as folder:
        work = Path(folder)
        export(work)
        for name, size in tiles.items():
            pack(work, name, size)
        for name in tiles:
            (work / f"{name}.png").replace(output / f"{name}.png")
