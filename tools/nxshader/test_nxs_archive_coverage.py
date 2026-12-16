# SwitchRecomp - Copyright 2026 MZ Labs
# Licensed under the GNU Affero General Public License v3.0, see LICENSE.txt and NOTICE.txt.

"""Coverage windows for draw work before a scene cue."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from nxs_archive_coverage import recommend


SHADER = '0123456789abcdef'
LOG = f"""[   0.00] Starting replay
[   9.00] [vk] replay up to frame 540, per frame: (no shader 0, no pipeline 0, no target 0 in all)
[   9.25] romfs: /Archive/minigame.nx.bea (1 KB)
[   9.75] [RED] shader {SHADER} is not in the shader cache
[  10.00] romfs: /stream/picker.bfstm (1 KB)
[  15.00] romfs: /Archive/minigame.nx.bea (1 KB)
[  15.10] [vk] replay up to frame 901, per frame: (no shader 2, no pipeline 0, no target 0 in all)
"""


class LeadInTests(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.romfs = Path(folder.name)
        (self.romfs / 'Archive').mkdir()

    def test_lead_in_includes_earlier_draw_but_endpoint_stays_after_cue(self):
        report = recommend(LOG, self.romfs, '/stream/picker.bfstm', lead_in=1,
                           until_romfs='/Archive/minigame.nx.bea', draw_skips=True)
        self.assertEqual(report['window_s'], 6)
        self.assertEqual(report['lead_in_s'], 1)
        self.assertEqual(report['unmatched_keys'], [SHADER])
        self.assertEqual(report['bracketing_draw_skips']['no_shader'], 2)

    def test_default_keeps_the_post_cue_window(self):
        report = recommend(LOG, self.romfs, '/stream/picker.bfstm', seconds=5)
        self.assertEqual(report['window_s'], 5)
        self.assertEqual(report['missing_keys'], 0)
        self.assertNotIn('lead_in_s', report)

    def test_fixed_duration_still_runs_for_the_requested_time_after_the_cue(self):
        report = recommend(LOG, self.romfs, '/stream/picker.bfstm', seconds=5, lead_in=1)
        self.assertEqual(report['window_s'], 6)
        self.assertEqual(report['missing_keys'], 1)

    def test_lead_in_rejects_missing_history_or_invalid_values(self):
        for value in (11, -1, float('inf'), float('nan')):
            with self.subTest(value=value), self.assertRaisesRegex(ValueError, 'lead-in'):
                recommend(LOG, self.romfs, '/stream/picker.bfstm', lead_in=value)


if __name__ == '__main__':
    unittest.main()
