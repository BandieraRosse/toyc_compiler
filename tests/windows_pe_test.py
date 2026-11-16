"""Build and execute Toyc PE programs with only the Toyc tools."""
from pathlib import Path
import struct
import subprocess
from windows_host_test import BIN, ROOT, run


def execute(path, *args, data=None):
    return subprocess.run([str(path), *map(str, args)], cwd=ROOT,
                          input=data, capture_output=True, timeout=20)


def build(source, output, runtime):
    obj = output.with_suffix(".o")
    run("toyc", source, "-o", obj)
    run("toyld", "--pe", runtime, obj, "-o", output)


def main():
    out = BIN / "pe-tests"
    out.mkdir(parents=True, exist_ok=True)
    runtime = out / "runtime.o"
    run("toyc", ROOT / "platform/windows/user_runtime.c", "-o", runtime)
    for name in ("hello", "echo", "cat"):
        build(ROOT / f"app/userland/{name}.c", out / f"{name}.exe", runtime)
    args = ["", "space value", 'a"b', "中文参数", "trailing\\"]
    result = execute(out / "hello.exe", *args)
    assert result.returncode == 0, result
    for i, arg in enumerate(args, 1):
        assert f"argv[{i}]={arg}\n".encode() in result.stdout, result.stdout
    result = execute(out / "echo.exe", "hello", "中文")
    assert result.returncode == 0 and result.stdout == "hello 中文\n".encode(), result
    content = bytes(range(256)) * 1000
    sample = out / "中文 binary file.dat"
    sample.write_bytes(content)
    result = execute(out / "cat.exe", sample)
    assert result.returncode == 0 and result.stdout == content, (result.returncode, len(result.stdout))
    result = execute(out / "cat.exe", data=content)
    assert result.returncode == 0 and result.stdout == content
    result = execute(out / "cat.exe", out / "missing")
    assert result.returncode != 0 and b"cat: cannot open" in result.stderr and not result.stdout
    source = out / "io.c"
    source.write_text('''#include "toyc_need.h"
char *message = "relocation works";
long wide = 0x123456789abcdef0;
int main(int argc, char **argv) {
    int fd, descriptors[2];
    if (wide != 0x123456789abcdef0 || argc != 2) return 10;
    /* Array lvalue leaves a Toyc temporary across the imported API call.
     * The Windows bridge must align its own stack, including stack arguments. */
    descriptors[0] = __openat(AT_FDCWD, argv[1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
    fd = descriptors[0];
    if (fd < 0) return 11;
    if (__write(fd, message, strlen(message)) != strlen(message)) return 12;
    if (__close(fd)) return 13;
    return 23;
}
''', encoding="utf-8")
    build(source, out / "io.exe", runtime)
    dest = out / "写入 file.txt"
    for _ in range(8):
        result = execute(out / "io.exe", dest)
        assert result.returncode == 23, result
        assert dest.read_bytes() == b"relocation works"
    image = (out / "io.exe").read_bytes()
    pe = struct.unpack_from("<I", image, 60)[0]
    assert image[pe:pe+4] == b"PE\0\0"
    assert struct.unpack_from("<H", image, pe+4)[0] == 0x8664
    assert struct.unpack_from("<H", image, pe+24+70)[0] & 0x140 == 0x140
    assert b"msvcrt" not in image.lower() and b"ucrtbase" not in image.lower()
    print("Windows PE: argv/UTF-8, stdin/stdout/stderr, binary files, create/write, int64, pointers and repeated runs PASS")


if __name__ == "__main__":
    main()
