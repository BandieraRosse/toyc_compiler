"""Separate translation units must preserve extern array shape and element type."""
from pathlib import Path
import os
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
tools = Path(sys.argv[1]).resolve()
runtime = Path(sys.argv[2]).resolve()
out = tools / 'extern-array-tests'
out.mkdir(parents=True, exist_ok=True)
suffix = '.exe' if os.name == 'nt' else ''
sources = {
    'data': 'int matrix[2][3]={{10,20,30},{40,50,60}};\nfloat values[2][2]={{1.5f,2.5f},{3.5f,4.5f}};\nunsigned char bytes[2][2]={{128,129},{254,255}};\n',
    'main': 'extern int matrix[2][3];\nextern float values[2][2];\nextern unsigned char bytes[2][2];\nextern int unused_missing[2][3];\nint main(void){int sum=0;for(int i=0;i<2;i++)for(int j=0;j<3;j++)sum+=matrix[i][j];if(sum!=210)return 1;if(values[1][1]!=4.5f)return 2;if(bytes[1][1]!=255)return 3;matrix[1][2]=99;if(matrix[1][2]!=99)return 4;return 0;}\n',
}
def run(args):
    p = subprocess.run(list(map(str,args)),cwd=root,capture_output=True,timeout=30)
    assert p.returncode==0,(args,p.returncode,p.stdout,p.stderr)

for name, text in sources.items():
    source=out/(name+'.c')
    source.write_text(text,encoding='utf-8')
    run([tools/('toyc'+suffix),source,'-o',out/(name+'.o')])
args=[tools/('toyld'+suffix)]
if suffix:
    args+=['--pe']
else:
    args+=[runtime.parent/'start.o']
exe=out/('extern-arrays'+suffix)
run(args+[runtime,out/'main.o',out/'data.o','-o',exe])
run([exe])
print('Extern arrays PASS: multidimensional read/write, float, unsigned bytes, unused declarations')
