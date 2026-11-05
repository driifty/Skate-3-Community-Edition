#!/usr/bin/env python3
"""Decode the retail rolling-grain sources for the C++ game audio runtime.

Usage: python -B tools/prepare_game_audio.py GAME_DATA VGMSTREAM_CLI OUTPUT_DIR
  GAME_DATA      owned Skate 3 data folder containing audio/grains.big
  VGMSTREAM_CLI  vgmstream-cli executable
  OUTPUT_DIR     a private/ directory; WAVs and a provenance manifest are written below it

The .grain containers are extracted from the retail EB BIG archive, decoded at their native
rate without normalization, and checked against both the .grain stream header and decoded WAV.
The archive members and expected counts come from the retail TU3 grain inventory documented in
research/SOUND_SYSTEM_CONTINUATION.md. This prepares source audio; it does not itself implement
the GrainPlayer scheduler or board surface routing.
"""
from __future__ import annotations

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
MEMBERS = (
    ("asphalt_rough_hard", 44100, 860080),
    ("asphalt_rough_soft", 48000, 956100),
    ("asphalt_smooth_hard", 44100, 968807),
    ("asphalt_smooth_soft", 44100, 963222),
    ("concrete_aggregate_hard", 48000, 1013604),
    ("concrete_aggregate_soft", 48000, 934573),
    ("concrete_rough_hard", 44100, 963228),
    ("concrete_rough_soft", 44100, 885096),
    ("concrete_smooth_hard", 44100, 930067),
    ("concrete_smooth_soft", 44100, 896308),
    ("metal_smooth_hard", 48000, 1049760),
    ("wood_ramp_hard", 44100, 840219),
    ("wood_ramp_soft", 44100, 776894),
    ("x_jet_rolling", 48000, 583305),
)


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def grain_header(data: bytes) -> tuple[int, int, int, int]:
    if len(data) < 24:
        raise ValueError("truncated grain member")
    header = struct.unpack_from(">I", data, 0)[0]
    duration = struct.unpack_from(">f", data, 4)[0]
    if not 112 <= header <= 176 or header >= len(data):
        raise ValueError(f"invalid grain stream offset {header}")
    word, flags = struct.unpack_from(">II", data, header)
    version, codec = word >> 28, (word >> 24) & 0xF
    channels, rate = ((word >> 18) & 0x3F) + 1, word & 0x3FFFF
    kind, samples = flags >> 30, flags & 0x1FFFFFFF
    if version > 1 or codec != 3 or channels != 1 or kind != 0 or not 8000 <= rate <= 48000 or not samples:
        raise ValueError(f"unsupported EAAC header v={version} codec={codec} ch={channels} rate={rate} samples={samples}")
    return header, rate, samples, duration


def main() -> None:
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    game, vgmstream, out = (Path(x).resolve() for x in sys.argv[1:])
    if "private" not in {p.lower() for p in out.parts}:
        raise SystemExit("Decoded game audio must stay under private/")
    archive = game / "audio" / "grains.big"
    if not archive.is_file() or not EXTRACT.is_file() or not vgmstream.is_file():
        raise SystemExit(f"missing input: archive={archive.is_file()} extractor={EXTRACT.is_file()} vgmstream={vgmstream.is_file()}")
    target_dir = out / "grains"
    target_dir.mkdir(parents=True, exist_ok=True)
    manifest = {"archive": str(archive), "archive_sha256": sha256(archive), "decoder": "vgmstream-cli", "grains": []}
    with tempfile.TemporaryDirectory(prefix="skate3-grains-") as tmp_name:
        tmp = Path(tmp_name)
        for name, expected_rate, expected_samples in MEMBERS:
            source = tmp / f"{name}.grain"
            subprocess.run([str(EXTRACT), str(archive), f"{name}.grain", str(source)], check=True,
                           stdout=subprocess.DEVNULL)
            raw = source.read_bytes()
            offset, rate, samples, duration = grain_header(raw)
            if (rate, samples) != (expected_rate, expected_samples):
                raise SystemExit(f"{name}: retail stream header changed: {(rate, samples)} != {(expected_rate, expected_samples)}")
            # The wrapper is not a vgmstream format. Its payload is the EA SNR+SNS stream.
            snr = tmp / f"{name}.snr"
            snr.write_bytes(raw[offset:])
            subprocess.run([str(vgmstream), "-i", "-o", "?f.wav", snr.name], cwd=tmp, check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            wav = tmp / f"{snr.name}.wav"
            with wave.open(str(wav), "rb") as decoded:
                channels, decoded_rate, width, frames = (decoded.getnchannels(), decoded.getframerate(),
                                                          decoded.getsampwidth(), decoded.getnframes())
            if (channels, decoded_rate, width, frames) != (1, rate, 2, samples):
                raise SystemExit(f"{name}: decoded WAV mismatch: {(channels, decoded_rate, width, frames)}")
            target = target_dir / f"{name}.wav"
            target.write_bytes(wav.read_bytes())
            manifest["grains"].append({"name": name, "container_sha256": hashlib.sha256(raw).hexdigest(),
                                       "stream_offset": offset, "rate": rate, "channels": channels,
                                       "samples": samples, "duration_seconds": duration,
                                       "wav_sha256": sha256(target)})
            print(f"GAME_AUDIO_GRAIN {name} {rate}Hz {samples} frames -> {target}", flush=True)
    manifest_path = target_dir / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"GAME_AUDIO_GRAINS decoded={len(manifest['grains'])} manifest={manifest_path}")


if __name__ == "__main__":
    main()
