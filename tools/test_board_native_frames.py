"""Synthetic checks for board_native_frames.py. No game data required."""
import pathlib
import struct
import subprocess
import sys
import tempfile
import unittest

TOOL = pathlib.Path(__file__).with_name('board_native_frames.py')
ROOT = (0.0, 0.089, 0.0)
POSITIONS = [(0.1, 0.12, 0.4), (-0.1, 0.12, 0.4), (0.0, 0.12, -0.4)]
NORMALS = [(0.0, 1.0, 0.0)] * 3
UVS = [(0.25, 0.5), (0.75, 0.5), (0.5, 0.125)]
TANGENTS = [(1.0, 0.0, 0.0), (0.999, 0.01, 0.0), (1.0, 0.0, 0.001)]
BINORMALS = [(0.0, 0.0, -1.0), (0.0, 0.002, -1.0), (0.0, 0.0, -0.999)]
STUB = f'''
def parse_rx2(path):
    return {{'bones': [{{'name': 'Skateboard_Root', 'bind_pos': {ROOT!r}}}],
             'meshes': [{{'positions': {POSITIONS!r}, 'normals': {NORMALS!r}, 'uvs': UVS,
                          'indices': [0, 1, 2], 'tangents': {TANGENTS!r}, 'binormals': {BINORMALS!r}}}]}}
UVS = {UVS!r}
'''


def bundle(uvs=UVS):
    vertices = b''.join(struct.pack('<10fI2f4b', *[p[a] - ROOT[a] for a in range(3)], *n, *uv, 0, 0, 1, 0, 0, 0, 0, 0, 0)
                        for p, n, uv in zip(POSITIONS, NORMALS, uvs))
    name = b'Retail_SkateBoard'
    tail = struct.pack('<3I', 0, 1, 2) + struct.pack('<H', len(name)) + name + struct.pack('<IIf', 0, 0, .5)
    tail += bytes([6, 6, 6]) + struct.pack('<112f', *([1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0] * 7))
    tail += struct.pack('<4f', .9, .25, .1, .01)
    return struct.pack('<8sIIII', b'S3SKTR03', 3, 3, 1, 0) + vertices + tail, tail


class BoardNativeFrameTests(unittest.TestCase):
    def run_tool(self, source_bytes):
        work = pathlib.Path(self.enterContext(tempfile.TemporaryDirectory()))
        (work / 'parser').mkdir()
        (work / 'parser' / 'rx2_skeleton.py').write_text(STUB)
        (work / 'cas' / 'SkateBoard').mkdir(parents=True)
        (work / 'cas' / 'SkateBoard' / '0x1.rx2').write_bytes(b'synthetic')
        (work / 'in.s3skater').write_bytes(source_bytes)
        out = work / 'out.s3skater'
        result = subprocess.run([sys.executable, '-B', str(TOOL), str(work / 'in.s3skater'), str(out),
                                 '--rx2-model-root', str(work / 'cas'), '--rx2-parser-dir', str(work / 'parser')],
                                capture_output=True, text=True)
        return result, out

    def test_frames_attached_bit_exact(self):
        source, tail = bundle()
        result, out = self.run_tool(source)
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        data = out.read_bytes()
        self.assertEqual(data[:8], b'S3SKTR07')
        self.assertEqual(data[8:24], source[8:24])
        self.assertEqual(data[24 + 3 * 56:], tail)
        for i in range(3):
            v = struct.unpack_from('<10fI3f', data, 24 + 56 * i)
            self.assertEqual(struct.pack('<3f', *v[3:6]), struct.pack('<3f', *TANGENTS[i]))
            self.assertEqual(struct.pack('<3f', *v[11:14]), struct.pack('<3f', *BINORMALS[i]))
            self.assertEqual(struct.pack('<2f', *v[6:8]), struct.pack('<2f', *UVS[i]))

    def test_mismatched_source_refused(self):
        source, _ = bundle(uvs=[UVS[1], UVS[0], UVS[2]])
        result, out = self.run_tool(source)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('mismatch', result.stderr + result.stdout)
        self.assertFalse(out.exists())


if __name__ == '__main__':
    unittest.main()
