#!/usr/bin/env python3
"""Optional PC-side sampler of one RetroArch layer's SurfaceFlinger latency ring.
No device logs or other applications' layer names are written to disk.
Use on Windows with Python 3 and adb on PATH, or pass --adb.
"""
import argparse
import csv
import json
from pathlib import Path
import shlex
import subprocess
import time
import zipfile

PACKAGE = 'com.retroarch.aarch64.test'
INVALID = (0, 9223372036854775807)


def parse_latency(text):
    """AOSP: refresh period, then desired / actual / ready timestamps (ns)."""
    refresh = None
    rows = {}
    for line in text.splitlines():
        parts = line.split()
        try:
            vals = [int(x) for x in parts]
        except ValueError:
            continue
        if len(vals) == 1 and refresh is None and 0 < vals[0] < 1000000000:
            refresh = vals[0]
        elif len(vals) == 3:
            desired, actual, ready = vals
            if actual <= 0 or actual in INVALID:
                continue
            rows[actual] = (desired if desired > 0 and desired not in INVALID else '',
                            actual, ready if ready > 0 and ready not in INVALID else '')
    return refresh, rows


def adb_shell(adb, cmd):
    return subprocess.check_output([adb, 'shell', cmd], text=True,
                                   stderr=subprocess.STDOUT, timeout=8)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--adb', default='adb')
    p.add_argument('--seconds', type=float, default=90)
    p.add_argument('--interval', type=float, default=.75)
    p.add_argument('--layer', help='Exact layer name; must belong to test package')
    p.add_argument('--output', type=Path, default=Path('retroarch-surfaceflinger.zip'))
    p.add_argument('--selftest', action='store_true')
    a = p.parse_args()
    if a.selftest:
        refresh, rows = parse_latency('8333333\n0 0 0\n10 20 15\n30 9223372036854775807 40\n50 60 9223372036854775807\n')
        assert refresh == 8333333 and rows == {20:(10,20,15),60:(50,60,'')}
        assert parse_latency('unavailable\n') == (None,{})
        print('Parser self-test passed.')
        return
    if not (a.seconds > 0 and .2 <= a.interval <= 1.5):
        p.error('seconds must be positive; interval must be 0.2–1.5 seconds')
    if a.output.exists():
        p.error('output already exists; choose a different --output filename')
    layers = [x.strip() for x in adb_shell(a.adb, 'dumpsys SurfaceFlinger --list').splitlines()
              if PACKAGE in x]
    # Prefer the same VRI layer used by the app-specific TimeStats histogram.
    candidates = [x for x in layers if x.startswith('VRI-')]
    if a.layer:
        if a.layer not in layers:
            p.error('specified test-package layer not found')
        layer = a.layer
    elif len(candidates) == 1:
        layer = candidates[0]
    else:
        print('Select one of the following test-package layers with --layer:')
        print('\n'.join(candidates or layers) or '(none; open RetroArch first)')
        return
    command = 'dumpsys SurfaceFlinger --latency ' + shlex.quote(layer)
    rows = {}; polls = []; refreshes = set(); previous = set()
    print('Collecting one RetroArch layer; enable the in-app recording and resume gameplay. Ctrl+C saves early.')
    start = time.monotonic()
    try:
        while time.monotonic() - start < a.seconds:
            t = time.monotonic()
            try:
                refresh, snapshot = parse_latency(adb_shell(a.adb, command))
                if refresh: refreshes.add(refresh)
                keys = set(snapshot)
                new = keys - rows.keys()
                overlap = len(previous & keys) if previous and keys else 0
                status = 'ok' if keys else 'empty'
                # No overlap may mean overwritten history or a changed layer.
                if previous and keys and not overlap: status = 'no_overlap'
                polls.append((round(t-start,6),len(keys),len(new),overlap,status))
                rows.update(snapshot)
                if keys: previous = keys
            except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
                polls.append((round(t-start,6),0,0,0,'adb_error'))
            if len(polls) >= 5 and not rows:
                print('No valid presentation timestamps: this layer/device may not support --latency. Use TimeStats or Perfetto instead.')
                break
            time.sleep(max(0,a.interval-(time.monotonic()-t)))
    except KeyboardInterrupt:
        pass
    # Keep only numeric timestamp records and capture coverage diagnostics.
    import io
    def as_csv(header, data):
        s=io.StringIO(); w=csv.writer(s); w.writerow(header); w.writerows(data); return s.getvalue()
    with zipfile.ZipFile(a.output,'w',compression=zipfile.ZIP_DEFLATED) as z:
        z.writestr('surfaceflinger.csv',as_csv(['desired_ns','actual_ns','ready_ns'],[rows[k] for k in sorted(rows)]))
        z.writestr('polls.csv',as_csv(['host_elapsed_s','rows','new','overlap','status'],polls))
        z.writestr('metadata.json',json.dumps({'source':'SurfaceFlinger --latency','package':PACKAGE,
            'refresh_periods_ns':sorted(refreshes),'poll_interval_s':a.interval,'unique_actual_timestamps':len(rows),
            'warning':'Legacy ring; no guaranteed complete coverage or exact mapping to core frames. Compare device monotonic timestamps to app start_monotonic_ns; exclude pre-capture rows.'},indent=2))
    print(f'Saved {len(rows)} distinct actual timestamps to {a.output}.')


if __name__ == '__main__':
    main()
