"""Build a private SD cache from NPJH-50465 Opening.pmf or the user's ISO."""
import argparse
import pathlib
import struct
import subprocess
import tempfile
import lz4.block


def atrac(pmf):
    # Private stream 1 has a four-byte substream header after the PES header.
    packets = bytearray()
    for i in range(2048, len(pmf), 2048):
        p = pmf.find(b'\0\0\1\xbd', i, i + 40)
        if p < 0:
            continue
        n = int.from_bytes(pmf[p+4:p+6], 'big')
        packets += pmf[p+13+pmf[p+8]:p+6+n]
    header = bytearray(96)
    header[:8] = b'EA3\x01\0\x60\xff\xff'
    header[32:36] = b'\1\0\x28\x5c'
    for i in range(0, len(packets)-751, 752):
        if packets[i:i+4] != b'\x0f\xd0\x28\x5c':
            raise ValueError('unexpected ATRAC3plus packet')
        header += packets[i+8:i+752]
    if len(header) < 100:
        raise ValueError('missing opening audio')
    return header


def prepare(source, output):
    pmf = (subprocess.check_output(['7z', 'e', '-so', str(source),
            'PSP_GAME/USRDIR/media/movie/Opening.pmf'])
           if source.suffix.lower() == '.iso' else source.read_bytes())
    if pmf[:4] != b'PSMF':
        raise ValueError('missing Opening.pmf')
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        folder = pathlib.Path(tmp)
        video = folder/'opening.pmf'
        sound = folder/'audio.oma'
        video.write_bytes(pmf)
        sound.write_bytes(atrac(pmf))
        pcm = subprocess.check_output(['ffmpeg','-v','error','-i',str(sound),
            '-ac','2','-ar','44100','-f','s16le','-'])
        # 30 Hz with 1470 sample pairs per packet. Frames are already in
        # the rotated RGB565 layout of the native 3DS top framebuffer.
        cmd = ['ffmpeg','-v','error','-i',str(video),'-vf',
               'fps=30,scale=400:226,pad=400:240:0:7,transpose=clock',
               '-pix_fmt','rgb565le','-f','rawvideo','-']
        dest = folder/'opening.dvf'
        with dest.open('wb') as f, subprocess.Popen(cmd,stdout=subprocess.PIPE) as proc:
            f.write(b'DVF1'+bytes(4))
            count = 0
            while True:
                frame = proc.stdout.read(192000)
                if not frame:
                    break
                if len(frame) != 192000:
                    raise ValueError('incomplete frame')
                data = lz4.block.compress(frame,store_size=False)
                f.write(struct.pack('<I',len(data)))
                f.write(pcm[count*5880:(count+1)*5880].ljust(5880,b'\0'))
                f.write(data)
                count += 1
            if proc.wait() or not count or abs(len(pcm)//5880-count)>45:
                raise ValueError('unexpected opening length')
            f.seek(4)
            f.write(struct.pack('<I',count))
        dest.replace(output)
        print(count, 'frames,', output.stat().st_size, 'bytes')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input',type=pathlib.Path)
    parser.add_argument('output',type=pathlib.Path)
    args = parser.parse_args()
    prepare(args.input,args.output)
