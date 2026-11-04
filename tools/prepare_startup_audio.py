#!/usr/bin/env python3
"""Decode the owned front-end Splice bank's samples for the startup viewer.

Usage: python -B tools/prepare_startup_audio.py GAME_DATA VGMSTREAM_CLI OUTPUT_DIR
  GAME_DATA      the owned data folder (contains audio/audiofiles.big)
  VGMSTREAM_CLI  vgmstream-cli.exe r2117 (zip SHA-256 6c4a8a38...dc6c, the Rust reference's pin)
  OUTPUT_DIR     a new folder under private/, e.g. private/startup-audio

Writes OUTPUT_DIR/sk8_menu/<n>.wav (sample n = the bank's n-th SNR stream, PCM16 at
its original rate/channels, nothing normalised) and manifest.json (bank and WAV SHA-256).
The patch tree stays in the game archive; the viewer reads it from audiofiles.big.
SNR stream layout (u32 version|codec|channels-1|rate; u32 type|loop|samples; blocks
{u8 flag 0x00/0x80, u24 size, u32 samples}) follows the Rust reference's
audio_formats.py, re-checked here against the bank's declared stream count.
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


def snr_at(data, offset):
    if offset + 16 > len(data):
        return None
    header, flags = struct.unpack_from('>II', data, offset)
    version, codec = header >> 28, (header >> 24) & 0xF
    channels, rate = ((header >> 18) & 0x3F) + 1, header & 0x3FFFF
    if version > 1 or codec != 3 or not 8000 <= rate <= 48000 or channels > 8:
        return None
    kind, looped, samples = flags >> 30, (flags >> 29) & 1, flags & 0x1FFFFFFF
    if kind != 0 or samples == 0:
        return None
    cursor, decoded = offset + (12 if looped else 8), 0
    while decoded < samples:
        if cursor + 8 > len(data):
            return None
        flag, size = data[cursor], struct.unpack_from('>I', data, cursor)[0] & 0xFFFFFF
        block = struct.unpack_from('>I', data, cursor + 4)[0]
        if flag not in (0x00, 0x80) or size <= 8 or cursor + size > len(data) or block == 0:
            return None
        decoded, cursor = decoded + block, cursor + size
        if flag == 0x80:
            break
    return (offset, cursor, channels, rate, samples) if decoded == samples else None


def streams(data):
    if data[:4] != b'SPLC':
        raise SystemExit('sk8_menu.bnk is not an SPLC bank')
    found, offset = [], 0
    while offset + 16 <= len(data):
        s = snr_at(data, offset)
        if s is None:
            offset += 1
        else:
            found.append(s)
            offset = s[1]
    if len(found) != struct.unpack_from('>I', data, 0x18)[0]:
        raise SystemExit('SNR stream count does not match the bank header')
    return found


BED = '23_Press_start_screen'  # ambience zone 5EADF1818A721AF9 (bed 23); docs/rendering/STARTUP.md


def decode_bed(game, vgmstream, out):
    """The press-start ambience bed: .snr header from ambienceresident.big, .sns body from
    ambience.big, decoded by vgmstream as a pair. Kept at its original 5 channels."""
    target = out / 'ambience' / f'{BED}.wav'
    if target.exists():
        print('STARTUP_AUDIO bed already decoded:', target)
        return
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        for archive, ext in (('ambienceresident.big', 'snr'), ('ambience.big', 'sns')):
            subprocess.run([str(EXTRACT), str(game / 'audio' / archive), f'{BED}.{ext}', str(tmp / f'{BED}.{ext}')],
                           check=True, stdout=subprocess.DEVNULL)
        header = (tmp / f'{BED}.snr').read_bytes()
        word = struct.unpack_from('>I', header, 0)[0]
        channels, rate = ((word >> 18) & 0x3F) + 1, word & 0x3FFFF
        samples = struct.unpack_from('>I', header, 4)[0] & 0x1FFFFFFF
        subprocess.run([str(vgmstream), '-i', '-o', '?f.wav', f'{BED}.snr'], cwd=tmp, check=True, stdout=subprocess.DEVNULL)
        source = tmp / f'{BED}.snr.wav'
        with wave.open(str(source)) as w:
            if (w.getnchannels(), w.getframerate(), w.getsampwidth()) != (channels, rate, 2):
                raise SystemExit('press-start bed: decoded format differs from its SNR header')
            frames = w.getnframes()
        if frames != samples:
            raise SystemExit(f'press-start bed: decoded {frames} frames, header declares {samples}')
        target.parent.mkdir(parents=True)
        target.write_bytes(source.read_bytes())
        (out / 'ambience' / 'manifest.json').write_text(json.dumps({
            'bed': BED, 'snr_sha256': hashlib.sha256(header).hexdigest(),
            'sns_sha256': hashlib.sha256((tmp / f'{BED}.sns').read_bytes()).hexdigest(),
            'channels': channels, 'rate': rate, 'samples': samples, 'decoder': 'vgmstream-cli r2117',
            'wav_sha256': hashlib.sha256(target.read_bytes()).hexdigest()}, indent=1))
    print('STARTUP_AUDIO bed', BED, channels, 'ch', rate, 'Hz', samples, 'frames ->', target)


def main():
    game, vgmstream, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    if 'private' not in {p.lower() for p in out.resolve().parts}:
        raise SystemExit('Decoded game audio must stay under private/')
    decode_bed(game, vgmstream, out)
    if (out / 'sk8_menu').exists():
        print('STARTUP_AUDIO sk8_menu already decoded:', out / 'sk8_menu')
        return
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        subprocess.run([str(EXTRACT), str(game / 'audio/audiofiles.big'), 'data/audio/sk8_menu.bnk', str(tmp / 'sk8_menu.bnk')],
                       check=True, stdout=subprocess.DEVNULL)
        data = (tmp / 'sk8_menu.bnk').read_bytes()
        names = []
        for n, (begin, end, _, _, _) in enumerate(streams(data)):
            (tmp / f'{n}.snr').write_bytes(data[begin:end])
            names.append(f'{n}.snr')
        subprocess.run([str(vgmstream), '-i', '-o', '?f.wav', *names], cwd=tmp, check=True, stdout=subprocess.DEVNULL)
        (out / 'sk8_menu').mkdir(parents=True)
        manifest = {'bank': 'data/audio/sk8_menu.bnk', 'bank_sha256': hashlib.sha256(data).hexdigest(),
                    'decoder': 'vgmstream-cli r2117', 'samples': []}
        for n, (_, _, channels, rate, samples) in enumerate(streams(data)):
            source = tmp / f'{n}.snr.wav'
            with wave.open(str(source)) as w:
                if (w.getnchannels(), w.getframerate(), w.getsampwidth()) != (channels, rate, 2):
                    raise SystemExit(f'sample {n}: decoded format differs from its SNR header')
                frames = w.getnframes()
            target = out / 'sk8_menu' / f'{n}.wav'
            target.write_bytes(source.read_bytes())
            manifest['samples'].append({'index': n, 'channels': channels, 'rate': rate, 'snr_samples': samples,
                                        'wav_frames': frames, 'sha256': hashlib.sha256(target.read_bytes()).hexdigest()})
        (out / 'manifest.json').write_text(json.dumps(manifest, indent=1))
    print('STARTUP_AUDIO', len(manifest['samples']), 'samples ->', out / 'sk8_menu')


if __name__ == '__main__':
    main()
