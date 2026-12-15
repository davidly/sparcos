"""Random SPARC programs must behave the same in the fast tier and the original instruction loop."""
import concurrent.futures
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
COUNT = int(os.environ.get('FAST_TIER_PROGRAMS', '20000'))
SEED = int(os.environ.get('FAST_TIER_SEED', '1'))


class FastTierTests(unittest.TestCase):
    def run_command(self, command):
        p = subprocess.run([str(c) for c in command], capture_output=True, text=True, timeout=1800)
        self.assertEqual(p.returncode, 0, p.stdout[-2000:] + p.stderr[-2000:])
        return p.stdout

    def build_softfloat(self, compiler, folder):
        softfloat = ROOT / 'third_party/softfloat'
        sources = sorted((softfloat / 'source').glob('*.c')) + sorted((softfloat / 'source/8086-SSE').glob('*.c'))

        def build(source):
            output = folder / (source.stem + '.o')
            self.run_command(compiler + ['-x', 'c', '-O2', '-w', '-DSOFTFLOAT_FAST_INT64', '-DINLINE_LEVEL=0',
                                         '-I' + str(softfloat), '-I' + str(softfloat / 'source/include'),
                                         '-I' + str(softfloat / 'source/8086-SSE'), '-c', source, '-o', output])
            return output

        with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, int(os.environ.get('EMULATOR_TEST_JOBS', str(os.cpu_count() or 1))))) as pool:
            return list(pool.map(build, sources))

    def test_random_programs(self):
        compiler = shlex.split(os.environ.get('CXX', '')) or [shutil.which('clang++') or shutil.which('g++') or '']
        if not compiler[0]:
            self.skipTest('A native GNU-compatible C++ compiler is required')
        with tempfile.TemporaryDirectory(prefix='fast-tier-') as temp:
            temp = Path(temp)
            programs = temp / 'programs.bin'
            objects = self.build_softfloat(compiler, temp)
            builds = {'fast': [], 'slow': ['-DSPARC_NO_FAST_TIER']}
            def build(item):
                name, flags = item
                self.run_command(compiler + ['-std=c++17', '-w', '-O2', '-DNDEBUG', '-DSPARCOS', '-DSPARCOS_SOFTFLOAT',
                                             '-fsigned-char', '-I' + str(ROOT)] + flags +
                                 [ROOT / 'tests/fast_tier_fuzz.cxx'] + objects + ['-o', temp / name])
            workers = min(2, int(os.environ.get('EMULATOR_TEST_JOBS', str(os.cpu_count() or 1))))
            with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, workers)) as pool:
                list(pool.map(build, builds.items()))
            self.run_command([temp / 'fast', 'dump', programs, COUNT, SEED])
            fast, slow = (self.run_command([temp / name, 'play', programs]).splitlines() for name in builds)
            self.assertEqual(len(slow), COUNT, slow[-1:])
            self.assertEqual(len(fast), COUNT, fast[-1:])
            different = [i for i in range(COUNT) if fast[i] != slow[i]]
            if different:
                details = [self.run_command([temp / name, 'play', programs, different[0]]) for name in builds]
                self.fail('%d of %d programs differ (seed %d). Program %d, fast then original:\n%s\n%s' %
                          (len(different), COUNT, SEED, different[0], *details))


if __name__ == '__main__':
    unittest.main()
