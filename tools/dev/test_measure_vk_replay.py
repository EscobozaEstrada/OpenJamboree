import importlib.util
from pathlib import Path
import tempfile
import unittest


spec = importlib.util.spec_from_file_location(
    'measure_vk_replay', Path(__file__).with_name('measure-vk-replay.py'))
measurement = importlib.util.module_from_spec(spec)
spec.loader.exec_module(measurement)

ARCHIVE = '/Archive/test.nx.bea'


class PresentMeasurementTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.replay = Path(temp.name)
        self.log = self.replay / 'Jamboree.log'
        self.log.write_text(f'[   1.00] romfs: {ARCHIVE} (10 KB)\n', encoding='utf-8')

    def host_trace(self, renderer):
        return [(stamp, renderer) for stamp in (990, 1010, 1020, 1090, 1110, 1250)]

    def measure_host(self, rows, **kwargs):
        csv = self.replay / 'host-presents.csv'
        csv.write_text('ms,renderer\n' + ''.join(f'{ms},{renderer}\n' for ms, renderer in rows),
                       encoding='utf-8')
        return measurement.measure(self.replay, ARCHIVE, 0.12, host_presents=True, **kwargs)

    def test_renderer_windows_use_the_log_clock(self):
        for renderer in ('opengl', 'vulkan'):
            with self.subTest(renderer=renderer):
                report = self.measure_host(self.host_trace(renderer))
                self.assertEqual(report['renderer'], renderer)
                self.assertEqual(report['intervals'], 4)
                self.assertEqual(report['median_ms'], 20)
                self.assertEqual(report['p95_ms'], 70)
                self.assertEqual(report['gaps_over_50_ms'], 1)
                self.assertEqual(report['presents_per_second'], 33.33)

    def test_later_window_includes_the_gap_ending_in_the_window(self):
        report = self.measure_host(self.host_trace('opengl'), offset=0.1)
        self.assertEqual(report['intervals'], 1)
        self.assertEqual(report['max_gap_ms'], 20)

    def test_largest_gaps_include_start_and_end_on_log_clock(self):
        report = self.measure_host(self.host_trace('vulkan'), largest_gaps=2)
        self.assertEqual(report['longest_gaps'], [
            {'duration_ms': 70, 'start_s': 1.02, 'end_s': 1.09},
            {'duration_ms': 20, 'start_s': 1.09, 'end_s': 1.11},
        ])

    def test_requires_later_scene_cue_and_rejects_overlap(self):
        cue = '/stream/results.bfstm'
        with self.assertRaisesRegex(ValueError, 'did not occur after'):
            self.measure_host(self.host_trace('opengl'), end_before=cue)
        with self.log.open('a', encoding='utf-8') as stream:
            stream.write(f'[   1.20] romfs: {cue} (1 KB)\n')
        self.assertEqual(self.measure_host(self.host_trace('opengl'), end_before=cue)['end_cue_s'], 1.2)
        with self.assertRaisesRegex(ValueError, 'window reaches the end cue'):
            self.measure_host(self.host_trace('opengl'), offset=0.08, end_before=cue)

    def test_rejects_reversed_and_mixed_samples(self):
        rows = self.host_trace('vulkan')
        with self.assertRaisesRegex(ValueError, 'increasing'):
            self.measure_host(rows[::-1])
        with self.assertRaisesRegex(ValueError, 'exactly one supported renderer'):
            self.measure_host(rows + [(1300, 'opengl')])

    def test_rejects_short_or_nonfinite_traces(self):
        rows = self.host_trace('opengl')
        with self.assertRaisesRegex(ValueError, 'do not cover'):
            self.measure_host(rows[:-1])
        with self.assertRaisesRegex(ValueError, 'finite'):
            self.measure_host(rows + [(float('inf'), 'opengl')])

    def test_legacy_vulkan_trace_still_aligns_by_guest_frame_number(self):
        with self.log.open('a', encoding='utf-8') as stream:
            stream.write('[   1.02] [nvn] frame pacing up to frame 2:\n')
            stream.write('[   1.11] [nvn] frame pacing up to frame 5:\n')
        (self.replay / 'frames.csv').write_text(
            'ms,n\n790,0\n810,1\n820,2\n890,3\n900,4\n910,5\n1050,6\n', encoding='utf-8')
        report = measurement.measure(self.replay, ARCHIVE, 0.12, largest_gaps=1)
        self.assertEqual(report['clock_spread_ms'], 0)
        self.assertEqual(report['max_gap_ms'], 70)
        self.assertNotIn('renderer', report)
        self.assertEqual(report['longest_gaps'], [
            {'duration_ms': 70, 'start_s': 1.02, 'end_s': 1.09},
        ])


if __name__ == '__main__':
    unittest.main()
