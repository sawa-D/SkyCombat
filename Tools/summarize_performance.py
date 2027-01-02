"""Prints the results of measure_performance.py as a table. Plain Python: python Tools/summarize_performance.py [fps cap]"""
import csv
import json
import os
import sys

FOLDER = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'Saved', 'Profiling')
SUFFIX = '_' + sys.argv[1] if len(sys.argv) > 1 else ''
# Held at 60 frames a second, every frame is about 16.7 ms: only count those that clearly missed their turn.
LIMIT = 20.0 if SUFFIX else 1000.0 / 60.0
csv.field_size_limit(1 << 30)


def number(text):
    try:
        return float(text)
    except (TypeError, ValueError):
        return None


def load(name):
    """Rows of numbers, without the metadata and the repeated header at the end."""
    with open(os.path.join(FOLDER, 'CSV', 'Sky_%s%s.csv' % (name, SUFFIX)), newline='', encoding='utf-8', errors='replace') as file:
        rows = list(csv.reader(file))
    header = rows[0]
    frames = [row for row in rows[1:] if len(row) >= len(header) - 1 and number(row[header.index('FrameTime')]) is not None]
    return header, frames


def line(label, times):
    if not times:
        return
    ordered = sorted(times)
    at = lambda share: ordered[min(len(ordered) - 1, int(len(ordered) * share))]
    over = 100.0 * sum(time > LIMIT for time in times) / len(times)
    print('%-26s %6d %7.1f %7.1f %7.1f %7.1f %7.1f %7.2f%%' % (label, len(times), sum(times) / len(times), at(0.5), at(0.95), at(0.99), ordered[-1], over))


if __name__ == '__main__':
    with open(os.path.join(FOLDER, 'sky_state%s.json' % SUFFIX)) as file:
        states = json.load(file)
    print('%-26s %6s %7s %7s %7s %7s %7s %8s' % ('ms', 'frames', 'mean', 'median', '95%', '99%', 'max', '>%.1f' % LIMIT))
    for name in ('straight', 'cloud', 'battle1', 'battle2', 'cloud2', 'boss'):
        # Files of an earlier run may lie about when only one was measured.
        if name not in states:
            continue
        header, frames = load(name)
        for column in ('FrameTime', 'GPUTime', 'GameThreadTime', 'RenderThreadTime', 'RHIThreadTime'):
            if column in header:
                place = header.index(column)
                line('%s %s' % (name, column), [value for value in (number(row[place]) for row in frames) if value is not None])
        # The script notes the state once per frame, starting with the first measured one.
        place = header.index('GPUTime')
        print('  GPU time by place:')
        pairs = [(number(row[place]), state) for row, state in zip(frames, states[name])]
        if name in ('battle2', 'cloud2'):
            line('  2 enemies in the air', [time for time, state in pairs if state[2] == 2])
        line('  outside cloud', [time for time, state in pairs if state[1] <= 0])
        line('  in cloud, under 100 m', [time for time, state in pairs if 0 < state[1] < 100])
        line('  in cloud, 100 m and more', [time for time, state in pairs if state[1] >= 100])
        print('  average speed %.0f m/s, enemies %s' % (sum(state[4] for state in states[name]) / len(states[name]), sorted({state[2] for state in states[name]})))
