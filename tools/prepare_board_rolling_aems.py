#!/usr/bin/env python3
"""Prepare the four retail Class_rolling AEMS banks and their S10A samples.

Usage: python -B tools/prepare_board_rolling_aems.py GAME_DATA VGMSTREAM_CLI OUTPUT_ROOT
GAME_DATA contains audio/audiofiles.big. OUTPUT_ROOT must stay under private/.
"""
from __future__ import annotations

import hashlib
import importlib.util
import json
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from retail_paths import big_extract  # noqa: E402
EXTRACT = big_extract()
TRICK_TOOL = ROOT / "tools/prepare_player_trick_audio.py"
BANKS = (
    "PatchBank_Rolling_Surfaces",
    "PatchBank_SpiderCracks",
    "PatchBank_Objects",
    "PatchBank_RocksBounce",
)

spec = importlib.util.spec_from_file_location("trick_audio_prepare", TRICK_TOOL)
trick = importlib.util.module_from_spec(spec)
assert spec.loader
spec.loader.exec_module(trick)


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def wav_info(path: Path) -> tuple[int, int, int, int]:
    with wave.open(str(path), "rb") as wav:
        return (wav.getnchannels(), wav.getframerate(), wav.getsampwidth(), wav.getnframes())


def main() -> None:
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    game, vgmstream, out = (Path(value).resolve() for value in sys.argv[1:])
    if "private" not in {part.lower() for part in out.parts}:
        raise SystemExit("Decoded game audio must stay under private/")
    archive = game / "audio" / "audiofiles.big"
    if not archive.is_file() or not EXTRACT.is_file() or not vgmstream.is_file():
        raise SystemExit(f"missing input: archive={archive.is_file()} extractor={EXTRACT.is_file()} decoder={vgmstream.is_file()}")

    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="skate3-board-rolling-") as scratch_name:
        scratch = Path(scratch_name)
        for name in BANKS:
            trick.BANK = name
            member = f"data/audio/{name}.abk"
            extracted = scratch / f"{name}.abk"
            subprocess.run([str(EXTRACT), str(archive), member, str(extracted)], check=True,
                           stdout=subprocess.DEVNULL)
            bank = extracted.read_bytes()
            slots = trick.s10a_slots(bank)
            snrs = []
            for slot, start, end, _channels, _rate, _frames in slots:
                source = scratch / f"{name}_{slot:04d}.snr"
                source.write_bytes(bank[start:end])
                snrs.append(source.name)
            subprocess.run([str(vgmstream), "-i", "-o", "?f.wav", *snrs], cwd=scratch,
                           check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

            target = out / name
            target.mkdir(parents=True, exist_ok=True)
            manifest = {"bank": member, "bank_sha256": sha256(bank),
                        "decoder": "vgmstream-cli r2117", "samples": []}
            (target / "bank.abk").write_bytes(bank)
            for slot, _start, _end, channels, rate, frames in slots:
                wav = scratch / f"{name}_{slot:04d}.snr.wav"
                actual = wav_info(wav)
                expected = (channels, rate, 2, frames)
                if actual != expected:
                    raise SystemExit(f"{name} S10A slot {slot}: decoded {actual}, expected {expected}")
                destination = target / f"{slot}.wav"
                data = wav.read_bytes()
                destination.write_bytes(data)
                manifest["samples"].append({"slot": slot, "channels": channels, "rate": rate,
                                            "frames": frames, "sha256": sha256(data)})
            (target / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
            print(f"BOARD_ROLLING_AEMS {name} slots={len(slots)} -> {target}", flush=True)


if __name__ == "__main__":
    main()
