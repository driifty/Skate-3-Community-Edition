# SPDX-License-Identifier: GPL-3.0-only
"""Synthetic tests only: no original shader bytes or formulas."""
from pathlib import Path
import re
import sys
import tempfile
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parent))
import shader_math


class MathNamingTests(unittest.TestCase):
    def setUp(self):
        self.meta = {"float_constants": [
            {"guest": 8, "packed": 1, "name": "m_params[2]"},
            {"guest": 250, "packed": 10, "name": "literal"}],
            "constants": [{"set": 3, "index": 5, "count": 1, "name": "i_diffuse"}]}

    def test_math_roundtrip_without_reordering(self):
        raw = ("#version 450\nvoid main() {\n"
               " vec4 v = xe_uniform_float_constants.float_constants[1].wzyx *\n"
               "          xe_uniform_float_constants.float_constants[10];\n"
               " v += xe_uniform_float_constants.float_constants[index];\n}\n")
        named, aliases = shader_math.named_glsl(raw, self.meta)
        self.assertEqual(len(aliases), 2)
        self.assertIn("m_params_2__c8.wzyx *", named)
        self.assertIn("float_constants[index]", named)
        # Remove annotation macros then reverse every alias: exact raw text.
        stripped = "\n".join(line for line in named.split("\n")
                             if not line.startswith(("// CTAB", "#define")))
        stripped = stripped.replace("#version 450\n\n", "#version 450\n", 1)
        for alias, expression in aliases.items():
            stripped = re.sub(r"\b" + re.escape(alias) + r"\b", lambda _: expression, stripped)
        self.assertEqual(stripped, raw)

    def test_unknown_mapping_refused(self):
        with self.assertRaises(ValueError):
            shader_math.named_glsl("#version 450\nxe_uniform_float_constants.float_constants[7];", self.meta)

    def test_instruction_bytes_text_preserved(self):
        raw = "/* 12 */ mad r0.xy__, c8.xyxy, r1.xyxy, c250.wwww\n/* 13 */ tfetch2D r1, r2, tf5\n"
        named = shader_math.annotated_listing(raw, self.meta)
        self.assertIn("c8 = m_params[2]", named)
        self.assertIn("tf5 = i_diffuse", named)
        self.assertEqual("\n".join(line.split("  // ")[0] for line in named.splitlines()) + "\n", raw)

    def test_generated_output_cannot_enter_source_tree(self):
        with tempfile.TemporaryDirectory() as temp:
            repo = Path(temp) / "source"
            with self.assertRaises(ValueError):
                shader_math.external_output(repo / "private/output", repo)
            with self.assertRaises(ValueError):
                shader_math.external_output(repo, repo)
            sibling = Path(temp) / "source-private"
            self.assertEqual(shader_math.external_output(sibling, repo), sibling.resolve())


if __name__ == "__main__":
    unittest.main()
