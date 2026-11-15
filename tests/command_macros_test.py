"""CLI macro ordering, source overrides and diagnostics for both frontends."""
from pathlib import Path
import os
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
tools = Path(sys.argv[1]).resolve()
out = tools / 'macro-tests'
out.mkdir(parents=True, exist_ok=True)
suffix = '.exe' if os.name == 'nt' else ''
def run(tool, *args, ok=True):
    p = subprocess.run([str(tools/(tool+suffix)), *map(str,args)], cwd=root, capture_output=True, timeout=30)
    assert (p.returncode == 0) == ok, (p.returncode,p.stdout,p.stderr)
    return p

source, reference = out/'macros.c', out/'reference.c'
reference.write_text('int main(void){return 42;}\n',encoding='utf-8')
run('toyc',reference,'-o',out/'reference.o')
source.write_text('#ifndef FEATURE\n#error feature missing\n#endif\n#ifdef REMOVED\n#error not removed\n#endif\nint main(void){return NUMBER;}\n',encoding='utf-8')
flags=['-DFEATURE','-DNUMBER=1','-D','NUMBER=42','-DREMOVED','-U','REMOVED']
run('toyc',source,*flags,'-o',out/'macros.o')
assert (out/'macros.o').read_bytes()==(out/'reference.o').read_bytes()
run('toypp',source,out/'macros.i',*flags)
assert 'return 42;' in (out/'macros.i').read_text(encoding='utf-8')
source.write_text('#define NUMBER 42\nint main(void){return NUMBER;}\n',encoding='utf-8')
run('toyc',source,'-DNUMBER=1','-o',out/'override.o')
assert (out/'override.o').read_bytes()==(out/'reference.o').read_bytes()
for tool in ['toyc','toypp']:
    for option in ['-D','-D1bad','-Ubad=value']:
        p=run(tool,source,'-o',out/'invalid.o',option,ok=False) if tool=='toyc' else run(tool,source,out/'invalid.i',option,ok=False)
        assert b'macro option' in p.stderr
print('Command macros PASS: -D/-U ordering, source override, standalone preprocessor and errors')
