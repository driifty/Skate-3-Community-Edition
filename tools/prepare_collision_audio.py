#!/usr/bin/env python3
"""Decode the three Splice banks used by TU3's player collision manager.

Usage: python -B tools/prepare_collision_audio.py GAME_DATA VGMSTREAM_CLI OUTPUT_DIR
GAME_DATA contains audio/audiofiles.big. OUTPUT_DIR must stay under private/.
The patch tree remains in the archive; decoded WAVs are local ignored runtime data.
"""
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
SCANNER = ROOT / 'tools/prepare_startup_audio.py'
BANKS = ('Skate_Collisions', 'Skate_Metal', 'HOM_Set_1')

spec = importlib.util.spec_from_file_location('startup_audio_scanner', SCANNER)
scanner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(scanner)


def main():
    game, vgmstream, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    if 'private' not in {part.lower() for part in out.resolve().parts}:
        raise SystemExit('Decoded game audio must stay under private/')
    audiofiles = game / 'audio' / 'audiofiles.big'
    for bank in BANKS:
        target_dir = out / bank
        manifest_path = target_dir / 'manifest.json'
        if manifest_path.is_file():
            print('COLLISION_AUDIO already decoded:', target_dir)
            continue
        with tempfile.TemporaryDirectory() as scratch:
            temp = Path(scratch)
            extracted = temp / f'{bank}.bnk'
            subprocess.run([str(EXTRACT), str(audiofiles), f'data/audio/{bank}.bnk', str(extracted)],
                           check=True, stdout=subprocess.DEVNULL)
            data = extracted.read_bytes()
            streams = scanner.streams(data)
            names = []
            for index, (begin, end, _channels, _rate, _samples) in enumerate(streams):
                name = f'{index}.snr'
                (temp / name).write_bytes(data[begin:end])
                names.append(name)
            # Keep each Windows command line short; some of these banks have over a
            # thousand independent SNR streams.
            for start in range(0, len(names), 48):
                subprocess.run([str(vgmstream), '-i', '-o', '?f.wav', *names[start:start + 48]], cwd=temp,
                               check=True, stdout=subprocess.DEVNULL)
            target_dir.mkdir(parents=True, exist_ok=True)
            manifest = {'bank': f'data/audio/{bank}.bnk',
                        'bank_sha256': hashlib.sha256(data).hexdigest(),
                        'decoder': 'vgmstream-cli r2117', 'samples': []}
            for index, (_begin, _end, channels, rate, frames) in enumerate(streams):
                source = temp / f'{index}.snr.wav'
                with wave.open(str(source)) as wav:
                    actual = (wav.getnchannels(), wav.getframerate(), wav.getsampwidth(), wav.getnframes())
                expected = (channels, rate, 2, frames)
                if actual != expected:
                    raise SystemExit(f'{bank} sample {index}: decoded {actual}, expected {expected}')
                target = target_dir / f'{index}.wav'
                target.write_bytes(source.read_bytes())
                manifest['samples'].append({'index': index, 'channels': channels, 'rate': rate,
                                            'frames': frames,
                                            'sha256': hashlib.sha256(target.read_bytes()).hexdigest()})
            manifest_path.write_text(json.dumps(manifest, indent=1))
        print('COLLISION_AUDIO', bank, len(streams), 'samples ->', target_dir)


if __name__ == '__main__':
    main()
