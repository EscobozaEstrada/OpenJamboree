# SwitchRecomp - Copyright 2026 MZ Labs
# Licensed under the GNU Affero General Public License v3.0, see LICENSE.txt and NOTICE.txt.
# Forks and derived works have to keep the credit to SwitchRecomp by MZ Labs and the startup screen.

"""Measure guest Vulkan or host renderer present intervals after an archive opens."""

import argparse
from bisect import bisect_left, bisect_right
import csv
import json
import math
from pathlib import Path
import re
import statistics


STAMP = r'^\[\s*(\d+(?:\.\d+)?)\] '
ROMFS = re.compile(STAMP + r'romfs: (/.*?) \(', re.MULTILINE)
PACING = re.compile(STAMP + r'\[nvn\] frame pacing up to frame (\d+):', re.MULTILINE)
DEFERRED_PIPELINES = re.compile(
    STAMP + r'\[vk\] deferred graphics pipelines: (\d+) key binds, (\d+\.\d+) ms resolving on recorder, '
    r'(\d+) failed binds, (\d+) skipped draws', re.MULTILINE)
PIPELINE_WORKER = re.compile(
    STAMP + r'\[vk\] draw pipeline worker: (\d+) completed, (\d+\.\d+) ms on worker, (\d+) recorder waits, '
    r'(\d+\.\d+) ms waiting, (\d+) taken by recorder, (\d+) queue full', re.MULTILINE)


def counter_deltas(pattern, names, log, start, end):
    before = [0] * len(names)
    after = None
    for stamp, *values in pattern.findall(log):
        at = float(stamp)
        if at > end:
            break
        after = [float(n) if '.' in n else int(n) for n in values]
        if at <= start:
            before = after
    if after is None:
        return None
    return {name: round(last - first, 1) for name, first, last in zip(names, before, after)}


def read_guest_presents(replay, log):
    with (replay / 'frames.csv').open(encoding='utf-8-sig', newline='') as stream:
        try:
            rows = [(int(row['n']), float(row['ms'])) for row in csv.DictReader(stream)]
        except (KeyError, TypeError, ValueError) as error:
            raise ValueError('frames.csv needs numeric n and ms columns') from error
    if len(rows) < 2 or any(
        n <= prev_n or not math.isfinite(ms) or ms <= prev_ms
        for (prev_n, prev_ms), (n, ms) in zip(rows, rows[1:])
    ) or not math.isfinite(rows[0][1]):
        raise ValueError('expected increasing frame numbers and finite, increasing present timestamps')

    presents = dict(rows)
    # The log and CSV start their clocks at different points. Match the same present by its frame number.
    offsets = [float(t) * 1000 - presents[int(n)] for t, n in PACING.findall(log) if int(n) in presents]
    if len(offsets) < 2:
        raise ValueError('need at least two frame-pacing records to align the clocks')
    spread = max(offsets) - min(offsets)
    if spread > 40:
        raise ValueError(f'frame-pacing clock offsets disagree by {spread:.1f} ms')
    return list(presents.values()), statistics.median(offsets), {'clock_spread_ms': round(spread, 2)}


def read_host_presents(replay):
    with (replay / 'host-presents.csv').open(encoding='utf-8-sig', newline='') as stream:
        try:
            rows = [(float(row['ms']), row['renderer']) for row in csv.DictReader(stream)]
        except (KeyError, TypeError, ValueError) as error:
            raise ValueError('host-presents.csv needs numeric ms and renderer columns') from error
    renderers = {renderer for _, renderer in rows}
    if renderers not in ({'opengl'}, {'vulkan'}):
        raise ValueError('expected exactly one supported renderer in host-presents.csv')
    timestamps = [stamp for stamp, _ in rows]
    if not all(math.isfinite(stamp) and stamp >= 0 for stamp in timestamps) or any(
        stamp <= previous for previous, stamp in zip(timestamps, timestamps[1:])
    ):
        raise ValueError('expected finite, increasing host present timestamps')
    return timestamps, 0, {'renderer': renderers.pop()}


def measure(replay, archive, seconds, offset=0, pipeline_work=False, host_presents=False, *,
            end_before=None, largest_gaps=0):
    log = (replay / 'Jamboree.log').read_text(encoding='utf-8', errors='replace')
    opens = ROMFS.finditer(log)
    opened = next((event for event in opens if event[2] == archive), None)
    if opened is None:
        raise ValueError(f'archive did not open: {archive}')
    entry_ms = float(opened[1]) * 1000
    start_s = float(opened[1]) + offset
    end_s = start_s + seconds
    deadline = None
    if end_before is not None:
        deadline = next((float(event[1]) for event in opens if event[2] == end_before), None)
        if deadline is None:
            raise ValueError(f'end cue did not occur after the start cue: {end_before}')
        if end_s >= deadline or math.isclose(end_s, deadline, rel_tol=0, abs_tol=1e-9):
            raise ValueError(f'window reaches the end cue {end_before} at {deadline:.2f} s')
    if host_presents:
        timestamps, clock_offset, metadata = read_host_presents(replay)
    else:
        timestamps, clock_offset, metadata = read_guest_presents(replay, log)
    start = entry_ms - clock_offset + offset * 1000
    end = start + seconds * 1000
    if timestamps[0] >= start or timestamps[-1] < end:
        raise ValueError('present samples do not cover the requested window')
    first = bisect_left(timestamps, start)
    last = bisect_right(timestamps, end)
    intervals = sorted((timestamps[i] - timestamps[i - 1], timestamps[i]) for i in range(first, last))
    gaps = [duration for duration, _ in intervals]
    if not gaps:
        raise ValueError('no presents in the requested window')
    report = {
        'replay': replay.name,
        'archive_s': round(entry_ms / 1000, 3),
        'window_s': seconds,
        'intervals': len(gaps),
        'median_ms': round(statistics.median(gaps), 2),
        'p95_ms': round(gaps[math.ceil(len(gaps) * .95) - 1], 2),
        'max_gap_ms': round(gaps[-1], 2),
        'gaps_over_50_ms': sum(gap > 50 for gap in gaps),
        **metadata,
    }
    if host_presents:
        report['presents_per_second'] = round(1000 * len(gaps) / sum(gaps), 2)
    if offset:
        report['offset_s'] = offset
    if deadline is not None:
        report['end_cue_s'] = deadline
    if largest_gaps:
        report['longest_gaps'] = [
            {
                'duration_ms': round(duration, 2),
                'start_s': round((present_end - duration + clock_offset) / 1000, 4),
                'end_s': round((present_end + clock_offset) / 1000, 4),
            }
            for duration, present_end in reversed(intervals[-largest_gaps:])
        ]
    if pipeline_work:
        report['deferred_pipelines'] = counter_deltas(
            DEFERRED_PIPELINES, ('key_binds', 'recorder_ms', 'failed_binds', 'skipped_draws'), log, start_s, end_s)
        report['pipeline_worker'] = counter_deltas(
            PIPELINE_WORKER, ('completed', 'worker_ms', 'recorder_waits', 'recorder_wait_ms', 'taken_by_recorder',
                              'queue_full'), log, start_s, end_s)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', required=True, help='exact RomFS archive path in Jamboree.log')
    parser.add_argument('--offset', type=float, default=0, help='seconds from archive open to window start (default: 0)')
    parser.add_argument('--seconds', type=float, default=20, help='window duration in seconds (default: 20)')
    parser.add_argument('--pipeline-work', action='store_true', help='include any logged pipeline counter deltas')
    parser.add_argument('--host-presents', action='store_true', help='read host-presents.csv instead of guest frames.csv')
    parser.add_argument('--end-before', metavar='ROMFS_PATH', help='require the window to finish before this later cue')
    parser.add_argument('--largest-gaps', type=int, default=0, metavar='N', help='report log times for the N longest gaps')
    parser.add_argument('replays', nargs='+', type=Path, help='folders containing Jamboree.log and a present CSV')
    args = parser.parse_args()
    if not math.isfinite(args.offset) or args.offset < 0:
        parser.error('--offset must be finite and nonnegative')
    if not math.isfinite(args.seconds) or args.seconds <= 0:
        parser.error('--seconds must be finite and positive')
    if args.largest_gaps < 0:
        parser.error('--largest-gaps must be nonnegative')
    reports = []
    for replay in args.replays:
        try:
            reports.append(measure(replay, args.archive, args.seconds, args.offset, args.pipeline_work,
                                   host_presents=args.host_presents, end_before=args.end_before,
                                   largest_gaps=args.largest_gaps))
        except (OSError, ValueError) as error:
            parser.error(f'{replay}: {error}')
    print(json.dumps(reports, indent=2))


if __name__ == '__main__':
    main()
