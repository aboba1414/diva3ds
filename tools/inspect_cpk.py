#!/usr/bin/env python3
"""Read-only inspection of user-local CPK archives."""
from pathlib import Path
import sys
ROOT = Path.home()/'.local/share/azahar-emu/sdmc/miku3ds/data/psp_game/usrdir/media/afs'
import struct, collections

def table(f,offset,tag):
    f.seek(offset)
    magic,flags,size=struct.unpack('<4sIQ',f.read(16))
    if magic!=tag or size>16<<20: raise ValueError((magic,size))
    b=f.read(size)
    sig,length,rows,strings,data,name,ncol,width,count=struct.unpack_from('>4sIIIIIHHI',b)
    if sig!=b'@UTF' or length+8!=len(b): raise ValueError(sig)
    def string(off):
        start=strings+8+off
        return b[start:b.index(0,start)].decode('utf8','replace')
    def value(pos,typ):
        fmt='> '+['B','b','H','h','I','i','Q','q','f','d','I','II'][typ]
        val=struct.unpack_from(fmt,b,pos)[0]
        return (string(val) if typ==10 else val), pos+struct.calcsize(fmt)
    cols=[]
    pos=32
    for i in range(ncol):
        flag,key=struct.unpack_from('>BI',b,pos)
        pos+=5
        mode,typ=flag>>4,flag&15
        v=0
        if mode==3: v,pos=value(pos,typ)
        elif mode not in (1,5): raise ValueError(flag)
        cols.append((string(key),typ,mode,v))
    for i in range(count):
        pos=rows+8+i*width
        row={}
        for key,typ,mode,v in cols:
            if mode==5: v,pos=value(pos,typ)
            row[key]=v
        if pos!=rows+8+(i+1)*width: raise ValueError(width)
        yield row

def entries(f):
    h=next(table(f,0,b'CPK '))
    base=min(h['TocOffset'],h['ContentOffset'])
    for r in table(f,h['TocOffset'],b'TOC '):
        r['offset']=base+r['FileOffset']
        r['path']='/'.join(filter(None,[r['DirName'],r['FileName']]))
        yield r

# Operand counts inferred from this corpus. Fail on unknown dialects.
ARGS={0:0,1:1,2:4,3:2,4:2,5:2,6:11,7:3,8:2,9:6,13:2,14:1,18:3,
      19:4,20:3,21:4,22:2,24:1,25:0,26:2,29:2,32:0,46:3,47:3}
NAMES=('starting','script','sound','data','umddata')

def chart(blob):
    words=struct.unpack('<%di'%(len(blob)//4),blob)
    i,last=0,-1
    while i<len(words):
        op=words[i]
        end=i+1+ARGS[op]
        if end>len(words): raise ValueError(('truncated DSC',i))
        if op==1:
            if words[i+1]<last: raise ValueError(('time reversal',i))
            last=words[i+1]
        yield i,op
        if not op:
            if end!=len(words): raise ValueError('DSC trailing words')
            return
        i=end
    raise ValueError('DSC missing END')

def inspect(root,out):
    import json, csv, re
    out.mkdir(parents=True,exist_ok=True)
    stats={}
    hist=collections.Counter()
    pvs=set()
    songs=set()
    with (out/'files.tsv').open('w',encoding='utf-8',newline='') as tree, (out/'dsc.tsv').open('w') as charts:
        w=csv.writer(tree,delimiter='\t',lineterminator='\n')
        w.writerow(('archive','ID','name','offset','stored','extracted','first16_hex','format'))
        charts.write('ID\tname\twords\tcommands\top6\n')
        for name in NAMES:
            p=root/('diva2ex'+name+'.cpk')
            size=p.stat().st_size
            ext,markers,formats=collections.Counter(),collections.Counter(),collections.Counter()
            with p.open('rb') as f:
                h=next(table(f,0,b'CPK '))
                rows=sorted(entries(f),key=lambda r:r['ID'])
                if len(rows)!=h['Files'] or len(set(r['ID'] for r in rows))!=len(rows):
                    raise ValueError('count or duplicate ID')
                f.seek(0)
                stats[p.name]=dict(bytes=size,header=f.read(48).hex(),fields=h,
                    extensions=ext,markers=markers,formats=formats)
                for r in rows:
                    off,n,path=r['offset'],r['FileSize'],r['path']
                    if off<h['ContentOffset'] or off+n>size: raise ValueError(path)
                    f.seek(off)
                    suffix=Path(path).suffix.lower()
                    ext[suffix]+=1
                    b=f.read(n if suffix in ('.igb','.dsc') else min(n,8192))
                    fmt=suffix[1:] if n else 'empty'
                    if b.startswith(b'CRILAYLA') or n!=r['ExtractSize']:
                        fmt='CRILAYLA' if b.startswith(b'CRILAYLA') else 'packed-unknown'
                    elif suffix=='.dsc':
                        c=collections.Counter(op for _,op in chart(b))
                        hist.update(c)
                        charts.write(f"{r['ID']}\t{path}\t{n//4}\t{sum(c.values())}\t{c[6]}\n")
                        pvs.add(int(path.split('_')[1]))
                    elif suffix=='.igb':
                        for key in ('igSkeleton','igAnimation','igVertexArray2','igTextureAttr',
                                    'igImage','igClut','igSkin','igMaterialAttr','igCamera'):
                            if key.encode()+b'\0' in b: markers[key]+=1
                    elif suffix in ('.adx','.aix'):
                        a=b
                        if suffix=='.aix':
                            m=re.fullmatch(r'BGM_PV_(\d+)\.aix',path)
                            if m: songs.add(int(m[1]))
                            pos=8+int.from_bytes(b[4:8],'big')
                            if b[:4]!=b'AIXF' or pos!=6144 or b[pos:pos+4]!=b'AIXP': raise ValueError(path)
                            a=b[pos+16:]
                        if a[:7]!=bytes.fromhex('80000024031204') or a[34:40]!=b'(c)CRI': raise ValueError(path)
                        fmt=f"{suffix[1:]}/ADX-{a[7]}ch-{int.from_bytes(a[8:12],'big')}Hz"
                    elif suffix=='.png' and not b.startswith(b'\x89PNG\r\n\x1a\n'):
                        raise ValueError(path)
                    formats[fmt]+=1
                    w.writerow((p.name,r['ID'],path,off,n,r['ExtractSize'],b[:16].hex(),fmt))
                    print(f"{p.name}/{path} id={r['ID']} off={off:#x} size={n} {b[:16].hex()} {fmt}")
            print(p.name,len(rows),dict(formats),dict(markers),file=sys.stderr)
    stats['PV']=dict(charts=sorted(pvs),audio=sorted(songs),missing_audio=sorted(pvs-songs))
    stats['opcodes']={k:dict(argc=ARGS[k],count=hist[k]) for k in sorted(hist)}
    (out/'summary.json').write_text(json.dumps(stats,ensure_ascii=False,indent=2)+'\n')
    print(stats['PV'],file=sys.stderr)

if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path,nargs='?',default=ROOT)
    parser.add_argument('--out',type=Path,default=Path('reports'))
    args=parser.parse_args()
    inspect(args.root,args.out)
