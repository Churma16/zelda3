"""Shared by the checks: the game folder, the Modern settings, the runner and its pictures."""
import os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

FOLDER = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else sys.exit('usage: %s GAME_FOLDER [RUNNER]' % sys.argv[0])
RUNNER = os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else os.path.dirname(__file__) + '/../headless_zelda3')
LEFT_OUT = ('ItemSwitchLRLimit', 'LockOnToggle', 'MapAllSecrets', 'CompanionApi')  # as in the launcher's Modern style


def modern_config(path):
    """Writes the launcher's Modern style: every feature on, 16:9 and 150% zoom out."""
    with open(FOLDER + '/zelda3.ini', newline='') as f:
        text = f.read()
    head, features = text.split('[Features]', 1)
    features = re.sub(r'(?m)^(\w+) = 0', lambda m: m[0] if m[1] in LEFT_OUT else m[1] + ' = 1', features)
    text = head + '[Features]' + features
    text = text.replace('ExtendedAspectRatio = 4:3', 'ExtendedAspectRatio = 16:9').replace('ZoomOut = 100', 'ZoomOut = 150')
    with open(path, 'w', newline='') as f:
        f.write(text)


def play(config, save, script, *options):
    r = subprocess.run([RUNNER, '--dir', FOLDER, '--config', config, '--ref', str(save), '--script', script, *options],
                       capture_output=True, text=True, errors='replace', timeout=120)
    if r.returncode:
        sys.exit('the runner failed (%d) with save %s, script %s\n%s' % (r.returncode, save, script, r.stderr[-2000:]))
    return r.stdout


def in_parallel(run, jobs):
    with ThreadPoolExecutor(max(4, os.cpu_count() // 2)) as pool:
        return list(pool.map(lambda job: run(*job), jobs))


def weather(area):  # Death Mountain, its Dark World side, and Misery Mire
    return next((k for k, areas in enumerate(({3, 5, 7}, {0x43, 0x45, 0x47}, {0x70})) if area in areas), None)


def picture(path):  # width, height, and the pixels
    with open(path, 'rb') as f:
        data = f.read()
    w, h = (int.from_bytes(data[k:k + 4], 'little', signed=True) for k in (18, 22))
    return w, -h, memoryview(data)[54:].cast('I')
