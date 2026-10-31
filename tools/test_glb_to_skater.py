"""Synthetic secondary-UV checks. No game data required."""
import unittest
import math
from glb_to_skater import secondary_uvs, derive_frames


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


class DerivedFrameTests(unittest.TestCase):
    def test_flat_quad_frame_is_orthonormal_and_crosses_to_the_normal(self):
        pos = [(0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0)]
        uv = [(0, 0), (1, 0), (1, 1), (0, 1)]
        t, b = derive_frames(pos, uv, [0, 1, 2, 0, 2, 3])
        for tv, bv in zip(t, b):
            self.assertAlmostEqual(math.sqrt(sum(x * x for x in tv)), 1.0, places=6)
            cross = (tv[1]*bv[2] - tv[2]*bv[1], tv[2]*bv[0] - tv[0]*bv[2], tv[0]*bv[1] - tv[1]*bv[0])
            self.assertAlmostEqual(cross[2], 1.0, places=6)  # triangles wind counter-clockwise about +Z
            self.assertAlmostEqual(sum(a * c for a, c in zip(tv, bv)), 0.0, places=6)

    def test_degenerate_uvs_still_give_a_valid_frame(self):
        t, b = derive_frames([(0, 0, 0), (1, 0, 0), (0, 0, 1)], [(0, 0)] * 3, [0, 1, 2])
        self.assertEqual(len(t), 3)
        self.assertAlmostEqual(math.sqrt(sum(x * x for x in t[0])), 1.0, places=6)


if __name__ == '__main__':
    unittest.main()
