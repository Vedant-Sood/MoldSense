"""Compile and run the actual platform-independent production C++ modules."""
import argparse
from pathlib import Path
import subprocess
import os

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument('--compiler', default='g++', help='g++, clang++, or full path to zig.exe')
args = parser.parse_args()
build = root/'build/tests'
build.mkdir(parents=True, exist_ok=True)
compiler_path = Path(args.compiler)
compiler = [str(compiler_path.resolve()) if compiler_path.is_file() else args.compiler]
if Path(args.compiler).stem == 'zig':
    compiler += ['c++']
    if os.name == 'nt':
        compiler += ['-target', 'x86_64-windows-gnu']
suffix = '.exe' if os.name == 'nt' else ''
sources = ['src/Analysis/MoldRiskEngine.cpp', 'src/Analysis/MoldVOCClassifier.cpp', 'src/Analysis/SpotScan.cpp', 'src/Sensors/WallMoisture.cpp', 'src/Sensors/HeaterScan.cpp', 'src/Sensors/Hp354Manager.cpp', 'src/Calibration/BaselineManager.cpp', 'src/Storage/StorageManager.cpp', 'src/Storage/ScanLog.cpp', 'src/UI/ResearchProtocol.cpp', 'src/UI/Console.cpp', 'src/UI/SpotScreen.cpp']
app_sources = ['src/App.cpp', 'src/UI/OLEDUI.cpp']
sketch = (root.parents[1]/'tools/one_shot_bme_ai_capture/one_shot_bme_ai_capture.ino').as_posix()
flags = ['-std=c++17', '-O2', '-Wall', '-Wextra', '-I'+str(root/'tests/mocks'), f'-DCAPTURE_SKETCH="{sketch}"']
# (name, test file, extra sources, extra flags, power-ons). The app test uses the real pin/timer code.
suites = [('core_tests', 'tests/test_core.cpp', [], ['-DMOLDSENSE_HOST_TEST'], [0]),
          ('spot_tests', 'tests/test_spot.cpp', [], ['-DMOLDSENSE_HOST_TEST'], [0]),
          ('app_tests', 'tests/test_app.cpp', app_sources, [], [1, 2, 3, 4])]
env = os.environ.copy()
env['ZIG_GLOBAL_CACHE_DIR'] = str(build/'zig-cache')
log = ''
builds = []
for name, test, extra, defines, boots in suites:
    command = compiler+flags+defines+[str(root/p) for p in [test]+sources+extra]+['-o', str(build/(name+suffix))]
    builds.append((name, subprocess.Popen(command, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env)))
failed = 0
for name, process in builds:
    output = process.communicate()[0]
    log += output
    if process.returncode:
        print(output)
        failed = process.returncode
(build/'compile.txt').write_text(log)
if failed:
    raise SystemExit(failed)
results = ''
for name, test, extra, defines, boots in suites:
    for boot in boots:
        env['MOLDSENSE_BOOT'] = str(boot)
        result = subprocess.run([str(build/(name+suffix))], text=True, capture_output=True, cwd=build, env=env)
        results += result.stdout+result.stderr
        print(result.stdout+result.stderr, end='')
        failed = failed or result.returncode
(build/'results.txt').write_text(results)
raise SystemExit(failed)
