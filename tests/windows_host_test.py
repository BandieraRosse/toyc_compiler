"""Native Windows host regression; does not claim Windows target support."""
from pathlib import Path
import os
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[1]
BIN = Path(os.environ.get("TOYC_TEST_BIN", ROOT / "build-windows")).resolve()
OUT = BIN / "host-tests"


def run(tool, *args, ok=True):
    result = subprocess.run([str(BIN / (tool + ".exe")), *map(str, args)],
                            cwd=ROOT, capture_output=True, timeout=30)
    if ok and result.returncode:
        raise AssertionError((tool, result.returncode, result.stdout, result.stderr))
    return result


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    source = OUT / "hello space.c"
    obj = OUT / "hello.o"
    source.write_text('long value = 0x123456789abcdef0;\n'
                      'int main(void) { return value == 0x123456789abcdef0 ? 7 : 9; }\n',
                      encoding="utf-8")
    run("toyc", source, "-o", obj)
    data = obj.read_bytes()
    assert data[:5] == b"\x7fELF\x02"
    assert struct.pack("<Q", 0x123456789ABCDEF0) in data, "64-bit constant truncated"
    source_unicode = OUT / "中文 source.c"
    source_unicode.write_bytes(source.read_bytes())
    unicode_obj = OUT / "中文 object.o"
    run("toyc", source_unicode, "-o", unicode_obj)
    assert unicode_obj.read_bytes() == data, "UTF-8 path changed code generation"

    start = OUT / "start.S"
    start.write_text('.text\n.globl __tlibc_start\n__tlibc_start:\n'
                     'call main\nmov %rax, %rdi\nmov $60, %rax\nsyscall\n',
                     encoding="utf-8")
    start_obj = OUT / "start.o"
    run("toyas", start, "-o", start_obj)
    exe = OUT / "hello-linux"
    run("toyld", start_obj, obj, "-o", exe)
    assert exe.read_bytes()[:5] == b"\x7fELF\x02"
    archive = OUT / "libhello.a"
    run("toyar", "rcs", archive, obj)
    assert b"hello.o" in run("toyar", "t", archive).stdout
    linked = OUT / "archive-linux"
    run("toyld", start_obj, archive, "-o", linked)
    assert linked.read_bytes() == exe.read_bytes(), "archive/direct links differ"
    run("toypp", source, OUT / "preprocessed.c")
    assert run("toyc", OUT / "missing.c", ok=False).returncode != 0
    assert run("toyld", obj, "-o", OUT / "missing-entry", ok=False).returncode != 0
    broken = OUT / "broken.c"
    broken.write_text("int main( {\n", encoding="utf-8")
    assert run("toyc", broken, "-o", OUT / "broken.o", ok=False).returncode != 0
    print("Windows host: compile/assemble/link/archive/preprocess, UTF-8 paths, int64 and errors PASS")


if __name__ == "__main__":
    main()
