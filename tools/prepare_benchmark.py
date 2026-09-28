"""Generate deterministic, synthetic 60-second Vorbis inputs. Requires ffmpeg."""
import subprocess
from pspctl import APP

APP.mkdir(parents=True, exist_ok=True)
for rate, seed in [(96, 1234), (160, 5678)]:
    subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-f', 'lavfi',
                    '-i', f'anoisesrc=d=60:c=pink:r=44100:a=0.15:s={seed}',
                    '-ac', '2', '-c:a', 'libvorbis', '-b:a', f'{rate}k', '-threads', '2',
                    '-y', str(APP / f'bench-{rate}.ogg')], check=True)
print('Generated 96 and 160 kbps benchmark inputs')
