"""Run platform-neutral compiler mechanism cases as native Windows PE files."""
from pathlib import Path
import re
import subprocess
from windows_host_test import BIN, ROOT, run


def main():
    out = BIN / 'semantics-tests'
    out.mkdir(parents=True, exist_ok=True)
    runtime = out / 'runtime.o'
    run('toyc', ROOT / 'platform/windows/user_runtime.c', '-o', runtime)
    passed, skipped, failures = [], [], []
    for source in sorted((ROOT / 'compiler-tests/basic').glob('*.c')):
        text = source.read_text(encoding='utf-8')
        if re.search(r'\b(__asm__|asm|syscall)\b', text):
            skipped.append(source.name)
            continue
        expected = re.search(r'EXPECT:\s*(\d+)', text)
        expected = int(expected[1]) if expected else 0
        obj, exe = out / (source.stem + '.o'), out / (source.stem + '.exe')
        try:
            run('toyc', source, '-o', obj)
            run('toyld', '--pe', runtime, obj, '-o', exe)
            p = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, timeout=10)
            assert p.returncode == expected, (p.returncode, expected, p.stdout, p.stderr)
            passed.append(source.name)
        except (AssertionError, subprocess.TimeoutExpired) as error:
            failures.append((source.name, str(error)))
    print(f'Windows C semantics: {len(passed)} passed; {len(skipped)} platform cases skipped; {len(failures)} failed')
    for name in skipped:
        print('SKIP Linux assembly:', name)
    for name, error in failures:
        print('FAIL', name, error)
    assert not failures


if __name__ == '__main__':
    main()
