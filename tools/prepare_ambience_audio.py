#!/usr/bin/env python3
"""Decode owned retail ambience pairs to native five-channel PCM16.
Usage: python -B tools/prepare_ambience_audio.py GAME_DATA VGMSTREAM_CLI PRIVATE_OUTPUT
Keeps source channel order/rate, checks all declared frame counts, and records hashes.
The 24 stems were independently enumerated from both retail ambience archives.
"""
import hashlib
import json
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from retail_paths import big_extract  # noqa: E402
EXTRACT = big_extract()
PIN = "6c4a8a3813864fefed081bbd337dbc0ad93bf88e0b92f5db98d7ab258b22dc6c"
STEMS = """01_dt_apt 02_dt_less_busy 03_dt_rez 04_dt_main 05_dt_parks 06_dt_open
07_univ_mt_high 08_univ_mt_low 09_univ_campus 10_univ_housing 11_indu_shipyard
12_indu_drydock 13_indu_quarry 14_reclaimed_a 15_indu_new_factory 16_spillway
17_space_park 18_skate_school 19_reclaimed_b 19_reclaimed_b_fix 20_indu_old_factory
21_interior_arena_amb 22_interior_tunnel_amb 23_Press_start_screen""".split()

def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()

def main():
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    game, decoder, output = map(lambda x: Path(x).resolve(), sys.argv[1:])
    if "private" not in {part.lower() for part in output.parts}:
        raise SystemExit("Owned decoded audio must remain under private/")
    package = decoder.parent / "vgmstream-win64.zip"
    if not package.is_file() or digest(package) != PIN:
        raise SystemExit("Requires the existing pinned vgmstream r2117 package")
    output.mkdir(parents=True, exist_ok=True)
    manifest = {"decoder": "vgmstream r2117", "decoder_archive_sha256": PIN,
                "decoder_exe_sha256": digest(decoder), "archives": {}, "beds": []}
    for archive in ("ambienceresident.big", "ambience.big"):
        manifest["archives"][archive] = digest(game / "audio" / archive)
    with tempfile.TemporaryDirectory() as temp:
        temp = Path(temp)
        for stem in STEMS:
            for archive, suffix in (("ambienceresident.big", "snr"), ("ambience.big", "sns")):
                subprocess.run([str(EXTRACT), str(game / "audio" / archive),
                                stem + "." + suffix, str(temp / (stem + "." + suffix))],
                               check=True, stdout=subprocess.DEVNULL)
            header = (temp / (stem + ".snr")).read_bytes()
            if len(header) < 8:
                raise ValueError("Truncated ambience header: " + stem)
            word, flags = struct.unpack_from(">II", header)
            version, codec = word >> 28, (word >> 24) & 15
            channels, rate = ((word >> 18) & 63) + 1, word & 0x3ffff
            frames = flags & 0x1fffffff
            looped = bool(flags & 0x20000000)
            loop_start = struct.unpack_from(">I", header, 8)[0] if looped else 0
            if loop_start >= frames: raise ValueError("Invalid ambience loop start")
            if version > 1 or codec != 3 or channels != 5 or rate != 48000 or not frames:
                raise ValueError("Unexpected retail ambience format: " + stem)
            target = output / (stem + ".wav")
            if not target.exists():
                subprocess.run([str(decoder), "-i", "-o", str(target), str(temp / (stem + ".snr"))],
                               check=True, stdout=subprocess.DEVNULL)
            with wave.open(str(target)) as wav:
                actual = (wav.getnchannels(), wav.getframerate(), wav.getsampwidth(), wav.getnframes())
            if actual != (channels, rate, 2, frames):
                raise ValueError(f"{stem}: decoded metadata {actual}, expected {(channels, rate, 2, frames)}")
            target.with_suffix(".s3loop").write_bytes(b"S3ALP001" + struct.pack("<III", loop_start, frames, int(looped)))
            manifest["beds"].append({"looped": looped, "loop_start": loop_start, "stem": stem, "channels": channels, "rate": rate, "frames": frames,
                                     "snr_sha256": digest(temp / (stem + ".snr")),
                                     "sns_sha256": digest(temp / (stem + ".sns")),
                                     "wav_sha256": digest(target)})
            print(f"AMBIENCE {stem}: {channels}ch {rate}Hz {frames} frames", flush=True)
    pending = output / "manifest.json.tmp"
    pending.write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    pending.replace(output / "manifest.json")
    print(f"AMBIENCE complete: {len(manifest['beds'])} beds -> {output}")

if __name__ == "__main__":
    main()
