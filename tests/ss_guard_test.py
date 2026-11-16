"""Windows SS opt-in path accident prevention, not a malicious-code sandbox."""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile


def main():
    binaries = Path(sys.argv[1]).resolve()
    output = Path(sys.argv[2]).resolve()
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="ss-guard-", dir=output) as directory:
        work = Path(directory)
        root = work / "ss-root"
        home = root / "home/player"
        home.mkdir(parents=True)
        (root / "bin").mkdir()
        headers = root / "sdk/include"
        headers.mkdir(parents=True)
        for name in ("toyc_need.h", "toy_user.h"):
            shutil.copy2(Path(__file__).resolve().parents[1] / "include" / name, headers / name)
        for exe in binaries.glob("*.exe"):
            shutil.copy2(exe, root / "bin" / exe.name)
        outside = work / "outside.txt"
        outside.write_bytes(b"OUTSIDE_UNCHANGED\n")
        sibling = work / "ss-root-other"
        sibling.mkdir()
        (sibling / "secret.txt").write_bytes(b"PRIVATE\n")
        env = {**os.environ, "SS_TOYC_ROOT": str(root), "PATH": str(root / "bin")}

        def run(name, *args, data=None, guarded=True):
            current = dict(env)
            if not guarded:
                current.pop("SS_TOYC_ROOT", None)
            return subprocess.run([str(root / "bin" / (name + ".exe")), *args],
                                  cwd=home, env=current, input=data,
                                  capture_output=True, timeout=20)

        def shell(text):
            return run("sh", "-c", text)

        assert run("cat", str(outside), guarded=False).stdout == outside.read_bytes()
        for path in (str(outside), str(sibling / "secret.txt"), "../../../outside.txt",
                     "//server/share/file", r"\\?\C:\file", "NUL", "file:stream", "file."):
            result = run("cat", path)
            assert result.returncode != 0 and b"OUTSIDE_UNCHANGED" not in result.stdout, (path, result)
        for command in (f'echo BAD >"{outside.as_posix()}"', f'echo BAD >>"{outside.as_posix()}"',
                        f'cat <"{outside.as_posix()}"', f'rm "{outside.as_posix()}"',
                        f'mv "{outside.as_posix()}" local.txt', f'cd "{work.as_posix()}"',
                        f'PATH="{work.as_posix()}"', f'"{binaries.as_posix()}/hello.exe"'):
            assert shell(command).returncode != 0, command
            assert outside.read_bytes() == b"OUTSIDE_UNCHANGED\n"
        assert shell("echo OK >/home/player/in.txt").returncode == 0
        result = shell("cat </home/player/in.txt|cat|wc")
        assert result.returncode == 0 and result.stdout == b"1 1 3\n", result
        assert shell('PATH="/bin"').returncode == 0
        script = home / "virtual.sh"
        script.write_text('cd /\ncd ..\npwd\ncd /home/player\necho VIRTUAL_OK\n', encoding="utf-8")
        result = run("sh", "-e", "/home/player/virtual.sh")
        assert result.returncode == 0 and b"VIRTUAL_OK" in result.stdout, result
        assert run("sh", str(outside)).returncode != 0
        # Real installed C compiler and own linker retain the edit/build/run path.
        source = home / "sample.c"
        source.write_text('#include "toy_user.h"\nint main(void){__printf("C_GUARD_OK\\n");return 23;}\n', encoding="utf-8")
        result = run("toyc", "/home/player/sample.c", "-I/sdk/include", "-o", "/home/player/sample.o")
        assert result.returncode == 0, result
        shutil.copy2(binaries.parent / "sdk/lib/runtime.o", home / "runtime.o")
        result = run("toyld", "--pe", "/home/player/runtime.o", "/home/player/sample.o",
                     "-o", "/home/player/sample.exe")
        assert result.returncode == 0, result
        assert shell("./sample").returncode == 23
        assert run("toyc", "/home/player/sample.c", "-I/sdk/include", "-o", str(work / "escaped.o")).returncode != 0
        assert not (work / "escaped.o").exists()
        link = home / "outside-link"
        created = subprocess.run(["cmd.exe", "/d", "/c", "mklink", "/J", str(link), str(sibling)],
                                 capture_output=True, timeout=10)
        assert created.returncode == 0, created
        try:
            assert run("cat", "outside-link/secret.txt").returncode != 0
            assert shell("echo BAD >outside-link/new.txt").returncode != 0
            assert not (sibling / "new.txt").exists()
            assert run("ls", "outside-link").returncode != 0
        finally:
            os.rmdir(link)  # Remove only the known junction; never recurse into its target.
        print("SS-GUARD PASS root paths, traversal, devices, PATH, redirects, scripts, junctions, C build/run")


if __name__ == "__main__":
    main()
