"""Verify sustained decoded audio at 96, 160 and 320 kbps in a running dev build."""
import argparse
import json
import re
import time
from pathlib import Path
from pspctl import APP, command, state, wait_for

def run(seconds, out):
    out.mkdir(parents=True, exist_ok=True)
    report = {'seconds_per_rate': seconds, 'phases': [], 'passed': False}
    try:
        for rate in (96, 160, 320):
            command('search', 'Daft Punk')
            wait_for(lambda s: not s['busy'] and not s['error'] and s['rows'] >= 10)
            command('quality', index=rate)
            wait_for(lambda s: s['bitrate'] == rate)
            log = APP / 'spotipsp.log'
            log_offset = log.stat().st_size
            before = state().get('pcm_bytes', 0)
            command('play', index=0)
            first = wait_for(lambda s: not s['loading'] and not s['paused'] and s.get('pcm_bytes', 0) > before + 176400 * 3)
            began = time.monotonic()
            last_pcm = first['pcm_bytes']
            last_progress = began
            next_report = began
            samples = []
            while True:
                now = time.monotonic()
                current = state()
                assert time.time() - (APP / 'state.json').stat().st_mtime < 10, 'App state stopped updating'
                assert current['status'] == 3, 'Player left ready state'
                if current['pcm_bytes'] != last_pcm:
                    last_pcm = current['pcm_bytes']
                    last_progress = now
                assert now - last_progress < 25, 'PCM stalled for 25 seconds'
                sample = {k: current.get(k) for k in ['bitrate', 'position_ms', 'pcm_bytes', 'nonzero_blocks', 'underruns', 'heap_used', 'heap_free', 'free', 'paused', 'loading', 'uri']}
                sample['elapsed'] = round(now - began, 3)
                samples.append(sample)
                (out / f'samples-{rate}.json').write_text(json.dumps(samples, indent=2))
                if now >= next_report:
                    print(f"{rate} kbps: {now-began:.0f}/{seconds}s, PCM={current['pcm_bytes']-first['pcm_bytes']}, underruns={current['underruns']-first['underruns']}, heap={current['heap_used']}", flush=True)
                    next_report = now + 30
                if now - began >= seconds:
                    break
                time.sleep(5)
            elapsed = time.monotonic() - began
            pcm_seconds = (current['pcm_bytes'] - first['pcm_bytes']) / 176400
            phase = dict(rate=rate, elapsed_seconds=round(elapsed, 3), pcm_seconds=round(pcm_seconds, 3), underruns=current['underruns']-first['underruns'], nonzero_blocks=current['nonzero_blocks']-first['nonzero_blocks'], heap_min=min(s['heap_used'] for s in samples), heap_max=max(s['heap_used'] for s in samples), tracks=len(set(s['uri'] for s in samples)))
            with log.open('rb') as stream:
                stream.seek(log_offset)
                selections = re.findall(r'audio bitrate requested=(\d+) selected=(\d+)', stream.read().decode(errors='replace'))
            phase['selected_rates'] = sorted({int(selected) for requested, selected in selections if int(requested) == rate})
            assert phase['selected_rates'] == [rate], f'Requested bitrate was not the actual audio variant: {phase}'
            assert pcm_seconds / elapsed > .92, f'Audio throughput below real time: {phase}'
            assert phase['nonzero_blocks'] > 0, 'Decoded output was silent'
            assert phase['underruns'] * 1024 / 44100 < elapsed * .005, f'Audio gaps exceed 0.5%: {phase}'
            assert phase['tracks'] >= (2 if seconds >= 600 else 1), 'Queue did not advance'
            report['phases'].append(phase)
            (out / 'soak.json').write_text(json.dumps(report, indent=2))
            print('PHASE PASS ' + json.dumps(phase), flush=True)
        report['passed'] = True
        print('PASS: sustained audio at every bitrate', flush=True)
    except BaseException as error:
        report['error'] = str(error)
        raise
    finally:
        (out / 'soak.json').write_text(json.dumps(report, indent=2))
        command('localpause')

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--seconds', type=int, default=1800, help='Duration at EACH bitrate')
    p.add_argument('--out', type=Path, default=Path('build/evidence'))
    args = p.parse_args()
    run(args.seconds, args.out)
