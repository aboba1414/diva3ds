"""Build a private SD cache from the user's existing NPJH-50465 ELF data."""
import argparse
from pathlib import Path

# Index of the blank immediately preceding line 1, relative to PV94 line 8.
START = dict(zip([37,39,40,41,53,65,*range(67,97)], [
    -1310,-1253,-1226,-1195,-1145,-1109,-1067,-1004,-980,-942,
    -907,-875,-853,-818,-793,-753,-722,-686,-631,-591,-557,-460,
    -425,-396,-358,-326,-298,-271,-239,-196,-149,-132,-48,-8,50,93
], strict=True))

def prepare(src):
    data=src.read_bytes()
    if data[:4]!=b'\x7fELF':
        raise ValueError('Expected the existing ELF version of NPJH-50465')
    out=bytearray(100*100*52)
    stops=[*list(START.values())[1:],139]
    for (pv,base),end in zip(START.items(),stops):
        for line in range(1,end-base):
            start=0x460813+51*(base+line)
            row=data[start:start+51]
            if len(row)!=51 or row[-1] or (line==1 and not row[0]):
                raise ValueError(f'Unexpected text table at PV{pv}, row {line}')
            text=row.partition(b'\0')[0]
            text.decode('cp932')
            off=(100*pv+line)*52
            out[off:off+len(text)]=text
    return out

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('elf',type=Path)
    parser.add_argument('cache',type=Path)
    args=parser.parse_args()
    data=prepare(args.elf)
    with args.cache.open('xb') as out:
        out.write(data)
    print(len(START),'songs,',len(data),'bytes')
