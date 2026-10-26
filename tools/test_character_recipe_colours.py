"""Synthetic recipe-v6 records and linear color binding checks."""
import struct
import unittest
from export_character_inputs import recipe_colour_rows
from generate_character_shader import make_bank, HEADER


class RecipeColourTests(unittest.TestCase):
    def test_v6_float_bits_and_ids(self):
        prefix = bytearray(24)  # empty name and component list
        values = (0.125,0.25,0.5,0.75,0.625,0.875)
        custom = struct.pack('>BIBII',1,6,1,1,1)
        row = struct.pack('>I6fQQ',7,*values,0x1234,0x5678)
        parsed = recipe_colour_rows(bytes(prefix)+custom+row,0)
        self.assertEqual(parsed[0]['base_rgb'],list(values[:3]))
        self.assertEqual(parsed[0]['highlight_rgb'],list(values[3:]))
        self.assertEqual(parsed[0]['model_id'],'0000000000001234')
        self.assertEqual(parsed[0]['material_id'],'0000000000005678')
        with self.assertRaises(ValueError):
            recipe_colour_rows(bytes(prefix)+struct.pack('>BIBII',1,7,1,1,1)+row,0)

    def test_modulation_is_not_squared_or_quantized(self):
        data = {'g_charattributes_default':{'rows':[]},'default_sh':{'rows':[]},
                'authored_sun':{'normalized_direction':[0,1,0], 'native_sky_environment':
                               {'fog_frame':{'ramp':[0]*4,'colour':[0]*4}}}}
        material = {'slot':'synthetic','instance_modulate_colors':[[.125,.25,.5,1],[.75,.625,.875,1]]}
        meta = {'textures':[], 'constants':[{'set':2,'name':'i_modulateColor1','index':16,'count':1},
                                           {'set':2,'name':'i_modulateColor2','index':17,'count':1}]}
        bank = make_bank(material,data,meta,1)
        self.assertEqual(bank[HEADER+64:HEADER+72],list(struct.unpack('<8I',struct.pack('<8f',*(material['instance_modulate_colors'][0]+material['instance_modulate_colors'][1])))))


if __name__=='__main__':
    unittest.main()
