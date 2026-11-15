"""Exercise the same ordinary C shell/tools on either native OS."""
from pathlib import Path
import os
import subprocess
import sys


def main():
    binaries = Path(sys.argv[1]).resolve()
    suffix = ".exe" if os.name == "nt" else ""
    work = binaries.parent / "userland-tests"
    work.mkdir(parents=True, exist_ok=True)

    def run(name, *args, data=None):
        return subprocess.run([str(binaries / (name + suffix)), *map(str, args)], cwd=work,
                              input=data, capture_output=True, timeout=15)

    result = run("sh", "-c", 'hello "space value" \'\' "a\\\"b"')
    assert result.returncode == 0, result
    assert b"argv[1]=space value\nargv[2]=\nargv[3]=a\"b\n" in result.stdout, result.stdout
    assert run("sh", "-c", "not_a_program").returncode == 127
    assert run("sh", "-c", "echo 'unfinished").returncode == 2
    result = run("sh", "-c", "echo before > accidental.txt")
    assert result.returncode == 2 and not result.stdout and not (work / "accidental.txt").exists()
    script = work / "script.sh"
    script.write_bytes(b"# comment\r\necho first\r\nhello second\r\nexit 17\r\necho unreachable\r\n")
    result = run("sh", script)
    assert result.returncode == 17 and b"first\n" in result.stdout and b"unreachable" not in result.stdout, result
    script.write_bytes(b"x" * 5000 + b"\nexit\n")
    assert run("sh", script).returncode == 2
    script.write_bytes(b"not_a_program\necho should_continue\n")
    result = run("sh", "-e", script)
    assert result.returncode == 127 and b"should_continue" not in result.stdout
    result = run("sh", script)
    assert result.returncode == 0 and b"should_continue" in result.stdout
    sample = work / "sample.dat"
    sample.write_bytes(bytes(range(256)) * 100)
    copied = work / "copied.dat"
    if copied.exists():
        copied.unlink()  # Only this test-owned fixture is replaced.
    assert run("cp", sample, copied).returncode == 0
    assert copied.read_bytes() == sample.read_bytes()
    assert run("cp", sample, copied).returncode != 0
    assert copied.read_bytes() == sample.read_bytes()
    assert run("cp", sample, sample).returncode != 0
    assert run("wc", data=b"one two\nthree\n").stdout == b"2 3 14\n"
    assert run("cat", data=b"\0\xff\r\n").stdout == b"\0\xff\r\n"
    directory = work / ("directory space " + str(os.getpid()))
    assert not directory.exists(), "previous test left a directory fixture"
    assert run("mkdir", directory).returncode == 0
    assert run("cp", sample, directory / "item.dat").returncode == 0
    assert run("ls", directory).stdout == b"item.dat\n"
    assert run("rmdir", directory).returncode != 0
    assert run("rm", directory).returncode != 0
    assert run("mv", directory / "item.dat", directory / "moved.dat").returncode == 0
    assert (directory / "moved.dat").read_bytes() == sample.read_bytes()
    assert run("cp", sample, directory / "other.dat").returncode == 0
    assert run("mv", directory / "other.dat", directory / "moved.dat").returncode != 0
    assert run("rm", directory / "other.dat", directory / "moved.dat").returncode == 0
    assert run("rmdir", directory).returncode == 0
    result = run("pwd")
    assert result.returncode == 0 and str(work).encode() in result.stdout, result
    script.write_text('cd "' + str(work).replace('\\', '/') + '"\npwd\n', encoding="utf-8")
    result = run("sh", script)
    assert result.returncode == 0 and str(work).encode() in result.stdout, result
    print("USERLAND PASS shell quotes/errors/scripts/exit, dispatch, binary IO/copy, cwd/list/mkdir/rm/rmdir/rename and overwrite protection")


if __name__ == "__main__":
    main()
