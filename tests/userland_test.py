"""Exercise the same ordinary C shell/tools on either native OS."""
from pathlib import Path
import os
import subprocess
import sys
import shutil
import tempfile


def main():
    binaries = Path(sys.argv[1]).resolve()
    suffix = ".exe" if os.name == "nt" else ""
    work = binaries.parent / "userland-tests"
    work.mkdir(parents=True, exist_ok=True)

    def run(name, *args, data=None, colors=False):
        executable = binaries / (name + suffix)
        if not executable.exists() and os.name != "nt":
            executable = binaries.parent / name
        return subprocess.run([str(executable), *map(str, args)], cwd=work,
                              input=data, capture_output=True, timeout=15,
                              env={**os.environ, "PATH": str(binaries), "TOYC_COLORS": "1" if colors else "0"})

    result = run("sh", "-c", 'hello "space value" \'\' "a\\\"b"')
    assert result.returncode == 0, result
    assert b"argv[1]=space value\nargv[2]=\nargv[3]=a\"b\n" in result.stdout, result.stdout
    assert run("sh", "-c", "not_a_program").returncode == 127
    assert run("sh", "-c", "echo 'unfinished").returncode == 2
    with tempfile.TemporaryDirectory(prefix="streams-", dir=work) as stream_directory:
        stream = Path(stream_directory)
        def shell(command, data=None):
            return run("sh", "-c", command, data=data)
        target = stream / "space file.txt"
        quoted = '"' + target.as_posix() + '"'
        assert shell('echo first>' + quoted).returncode == 0
        assert shell('echo second >>' + quoted).returncode == 0
        result = shell('cat<' + quoted + '|cat|wc')
        assert result.returncode == 0 and result.stdout == b"2 2 13\n", result
        assert shell('echo replaced >' + quoted).returncode == 0
        assert target.read_bytes() == b"replaced\n"
        binary = bytes(range(256)) * 4096  # exceeds pipe capacity; requires concurrent stages
        result = shell('cat|cat|cat|wc', binary)
        assert result.returncode == 0 and result.stdout.endswith(str(len(binary)).encode() + b"\n"), result
        result = shell('cat | cat >' + quoted, binary)
        assert result.returncode == 0 and not result.stdout and target.read_bytes() == binary, result
        assert shell("echo 'a|b>c' \\| \\>").stdout == b"a|b>c | >\n"
        assert shell('echo ok | not_a_program').returncode == 127
        assert shell('not_a_program | cat').returncode == 0  # last stage, no pipefail
        assert shell('yes | hello').returncode == 0  # early reader close must release the writer
        assert shell('cat <"' + (stream / 'missing').as_posix() + '"').returncode == 1
        for invalid in ('echo x |', '| cat', 'echo x || cat', 'echo x &', 'cat <<x', 'echo x >', 'echo x 2>file'):
            assert shell(invalid).returncode == 2, invalid
        assert shell('echo bad >' + quoted + '|').returncode == 2
        assert target.read_bytes() == binary  # syntax rejection opens no files
        assert shell('echo ' + '|cat' * 7).returncode == 0
        assert shell('echo ' + '|cat' * 8).returncode == 2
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
    assert run("ls", directory, colors=True).stdout == b"\x1b[0mitem.dat\x1b[0m\n"
    assert run("mkdir", directory / "subdir").returncode == 0
    assert b"\x1b[1;34msubdir/\x1b[0m\n" in run("ls", directory, colors=True).stdout
    assert run("rmdir", directory / "subdir").returncode == 0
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
    with tempfile.TemporaryDirectory(prefix="path-", dir=work) as directory_name:
        directory = Path(directory_name)
        first, second = directory / "first space", directory / "second"
        first.mkdir(); second.mkdir()
        shutil.copy2(binaries / ("hello" + suffix), first / ("probe" + suffix))
        shutil.copy2(binaries / ("echo" + suffix), second / ("probe" + suffix))
        paths = str(first).replace("\\", "/") + ":" + str(second).replace("\\", "/")
        script.write_text('export PATH="' + paths + '"\nprobe ordered\n', encoding="utf-8")
        result = run("sh", "-e", script)
        assert result.returncode == 0 and b"argv[1]=ordered" in result.stdout, result
        script.write_text('PATH="' + str(second).replace("\\", "/") + '"\nprobe second\n', encoding="utf-8")
        assert run("sh", "-e", script).stdout == b"second\n"
        local = work / ("path-local-" + str(os.getpid()) + suffix)
        assert not local.exists()
        try:
            shutil.copy2(binaries / ("hello" + suffix), local)
            assert run("sh", "-c", local.stem).returncode == 127  # no implicit cwd search
            assert run("sh", "-c", "./" + local.name + " explicit").returncode == 0
            script.write_text('PATH=""\n' + local.stem + ' empty_path\n', encoding="utf-8")
            result = run("sh", "-e", script)
            assert result.returncode == 0 and b"empty_path" in result.stdout, result
        finally:
            local.unlink()
        script.write_text('export PATH="' + str(second).replace("\\", "/") + ':$PATH"\nsh -c "probe inherited"\necho \'$PATH\'\n', encoding="utf-8")
        result = run("sh", "-e", script)
        assert result.returncode == 0 and result.stdout == b"inherited\n$PATH\n", result
        # Child exit 127 is an executed program, not a failed PATH candidate.
        source = directory / "exit.c"
        source.write_text("int main(void){return 127;}\n", encoding="utf-8")
        obj = directory / "exit.o"
        assert run("toyc", source, "-o", obj).returncode == 0
        runtime = binaries.parent / "sdk/lib/runtime.o" if os.name == "nt" else binaries / "runtime.o"
        objects = [runtime, obj] if os.name == "nt" else [binaries / "start.o", runtime, obj]
        flags = ["--pe"] if os.name == "nt" else []
        result = run("toyld", *flags, *objects, "-o", first / ("probe" + suffix))
        assert result.returncode == 0, result
        script.write_text('PATH="' + paths + '"\nprobe must_not_fall_through\n', encoding="utf-8")
        result = run("sh", "-e", script)
        assert result.returncode == 127 and b"must_not_fall_through" not in result.stdout, result
        source.write_text("int main(void){return -1;}\n", encoding="utf-8")
        assert run("toyc", source, "-o", obj).returncode == 0
        result = run("toyld", *flags, *objects, "-o", first / ("probe" + suffix))
        assert result.returncode == 0, result
        result = run("sh", "-e", script)
        assert result.returncode == (0xffffffff if os.name == "nt" else 255) and not result.stdout, result
    print("USERLAND PASS shell quotes/errors/scripts/exit, dispatch, binary IO/copy, cwd/list/mkdir/rm/rmdir/rename and overwrite protection")
    print("PATH PASS ordered search, spaces, drive paths, explicit paths, cwd exclusion, expansion and child inheritance/exit")


if __name__ == "__main__":
    main()
