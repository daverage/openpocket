"""Linear disassembly of a range of the decoded Alpha 14 app (file offsets).  usage: dis.py START LEN   (hex ok)"""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import analyse
from pi32v2isa import codec
app = analyse.extract(); an = analyse.Analyzer(app)
off = int(sys.argv[1], 0); end = off + int(sys.argv[2], 0)
while off < end:
    d = an.decode(off)
    if d is None:
        print(f"{off:#07x} {analyse.mapped(off):#010x}  .half {int.from_bytes(app[off:off+2],'little'):#06x}"); off += 2; continue
    print(f"{off:#07x} {analyse.mapped(off):#010x}  {codec.format(d[0], d[1])}"); off += d[2]
