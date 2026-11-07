"""Synthetic adapter checks; no proprietary shader fixtures."""
import unittest
from generate_character_shader import adapt, make_bank, program_id, HEADER


class CharacterAdapterTests(unittest.TestCase):
    def test_equation_roundtrip(self):
        source = '''void main()
{
    precise vec4 r = xe_uniform_float_constants.float_constants[0];
    r += xe_in_interpolator_0;
    xe_out_fragment_data_0 = r;
    uint test = bitfieldExtract(xe_uniform_system_constants.flags, int(16u), int(3u));
}
'''
        meta = {'textures': [], 'float_constants': [{'packed': 0, 'guest': 2, 'name': 'input'}]}
        _, body, proof = adapt('synthetic', meta, source)
        self.assertTrue(proof['equation_roundtrip_exact'])
        self.assertIn('precise vec4 r = c[0];', body)
        self.assertIn('r += inputs[0];', body)
        with self.assertRaises(ValueError):
            adapt('synthetic', meta, source.replace('    precise', '    c = 1;\n    precise'))
        with self.assertRaises(ValueError):
            adapt('synthetic', meta, source.replace('int(16u)', 'int(17u)'))

    def test_skatepark_program_reads_the_default_bank(self):
        # A `skatepark` program (research/SHADOWS.md 10): shared inputs come from the `default` program's registers by name, the
        # park inputs from the frame, and the projected lightmap's fetch takes the V-flip bridge (roundtrip still exact).
        source = '''void main()
{
    precise vec4 r = xe_uniform_float_constants.float_constants[0] + xe_uniform_float_constants.float_constants[1];
    r += textureLod(sampler2DArray(xe_texture1_2d_u, xe_sampler1_fff), vec3(r.xy, 0.0), 0.0);
    xe_out_fragment_data_0 = r;
    uint test = bitfieldExtract(xe_uniform_system_constants.flags, int(16u), int(3u));
}
'''
        meta = {'textures': [{'fetch': 1, 'name': 'skateparkProjectedLightmap'}],
                'float_constants': [{'packed': 0, 'guest': 9, 'name': 'm_params[0]'},
                                    {'packed': 1, 'guest': 0, 'name': 'g_skateparkProjectedTransform[0]'}]}
        bank = {'float_constants': [{'packed': 0, 'guest': 5, 'name': 'm_params[0]'}]}
        _, body, proof = adapt('synthetic_skateparkPS', meta, source, bank_meta=bank)
        self.assertTrue(proof['equation_roundtrip_exact'])
        self.assertIn('c[0]=s3_native_constant(profile, 5);', body)
        self.assertIn('c[1]=s3_frame.park_projected[0];', body)
        self.assertIn('s3_projected_lod(sampler2D(xe_texture1_2d_u,', body)
        self.assertIn('#define xe_sampler1_fff samplers[1]', body)
        with self.assertRaisesRegex(ValueError, 'no register'):
            adapt('synthetic_skateparkPS', meta, source, bank_meta={'float_constants': []})

    def test_banks_preserve_inputs_and_require_maps(self):
        data = {'g_charattributes_default': {'rows': []}, 'default_sh': {'rows': []},
                'authored_sun': {'normalized_direction': [0,1,0], 'native_sky_environment':
                                {'fog_frame': {'ramp': [1,2,3,4], 'colour': [5,6,7,8]}}}}
        material = {'slot': 'synthetic', 'decoded_textures_rgba': {}}
        meta = {'textures': [{'name': 'i_normal'}], 'constants': []}
        with self.assertRaisesRegex(ValueError, 'Missing native texture'):
            make_bank(material, data, meta, 1)
        material['decoded_textures_rgba']['normal'] = {}
        words = make_bank(material, data, meta, program_id('synthetic'))
        self.assertEqual(len(words), 1064)
        self.assertEqual(words[8], 0x53334e31)
        self.assertEqual(words[10], 2)
        self.assertEqual(words[11], 0)
        meta['program']='cac_hair_defaultPS'
        self.assertEqual(make_bank(material, data, meta, program_id('synthetic'))[11],1)
        self.assertEqual(words[HEADER], 0x7fc00000)
        self.assertEqual(words[1056], 0x3f800000)
        self.assertNotEqual(program_id('synthetic'), program_id('other'))
        self.assertEqual(program_id('synthetic'), program_id('synthetic'))
        meta['constants'] = [{'set': 2, 'name': 'unknown_native_input', 'index': 0, 'count': 1}]
        with self.assertRaisesRegex(ValueError, 'Unbound native float input'):
            make_bank(material, data, meta, 1)


if __name__ == '__main__':
    unittest.main()
