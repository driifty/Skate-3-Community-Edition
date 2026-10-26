"""Synthetic secondary-UV checks. No game data required."""
import unittest
from glb_to_skater import secondary_uvs


class SecondaryUVTests(unittest.TestCase):
    def setUp(self):
        self.uv0 = [(0.125, 0.25), (0.5, 0.75), (1.0, 0.0)]
        self.uv1 = [(-0.25, 0.75), (0.875, 0.625), (0.0, 1.0)]
        self.indices = [0, 1, 2]
        self.native = {'uvs': self.uv0, 'uvs2': self.uv1, 'indices': self.indices}

    def test_distinct_signed_uv_stream_retained(self):
        self.assertEqual(secondary_uvs(self.uv0, self.uv1, None, self.indices, 'Retail_Hair'), self.uv1)
        self.assertEqual(secondary_uvs(self.uv0, None, self.native, self.indices, 'Retail_Hair'), self.uv1)

    def test_wrong_mesh_and_missing_hair_uv_refused(self):
        with self.assertRaisesRegex(ValueError, 'topology mismatch'):
            secondary_uvs(self.uv0, None, self.native, [0,2,1], 'Retail_Hair')
        with self.assertRaisesRegex(ValueError, 'primary UV'):
            secondary_uvs(list(reversed(self.uv0)), None, self.native, self.indices, 'Retail_Hair')
        with self.assertRaisesRegex(ValueError, 'requires TEXCOORD_1'):
            secondary_uvs(self.uv0, None, None, self.indices, 'Retail_Hair')

    def test_invalid_stream_refused(self):
        for invalid in (self.uv1[:2], [(float('nan'),0)]*3):
            with self.assertRaisesRegex(ValueError, 'malformed secondary UV'):
                secondary_uvs(self.uv0, invalid, None, self.indices, 'Retail_Hair')


if __name__ == '__main__':
    unittest.main()
