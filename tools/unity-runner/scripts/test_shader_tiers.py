"""Hardware tier pairing tests without game files."""
import unittest

from unity_gles3 import source_tier


class ShaderTiersTest(unittest.TestCase):
    def test_shared_programs_win(self):
        vs, ps = [{'m_GpuProgramType': 15}], [{'m_GpuProgramType': 17}]
        self.assertEqual(3, source_tier([vs] * 4, [ps] * 4))
        self.assertEqual(0, source_tier([vs, vs, vs, []], [ps, ps, ps, []]))

    def test_both_stages_must_match(self):
        vs, ps = [{'m_GpuProgramType': 16}], [{'m_GpuProgramType': 18}]
        self.assertEqual(1, source_tier([vs, vs, [], vs], [[], ps, [], vs]))
        self.assertIsNone(source_tier([vs, [], [], []], [[], ps, [], []]))
        self.assertIsNone(source_tier([], []))


if __name__ == '__main__':
    unittest.main()
