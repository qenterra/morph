"""Verify the installer's actual RT_GROUP_ICON members and export the largest one as PNG."""
import argparse
import hashlib
from pathlib import Path
import struct
import zlib


def entries(raw, stride):
    count = struct.unpack_from("<H", raw, 4)[0]
    return [raw[6 + i * stride:6 + (i + 1) * stride] for i in range(count)]


def images(raw):
    result = {}
    for entry in entries(raw, 16):
        w, h, _, _, _, _, n, off = struct.unpack("<BBBBHHII", entry)
        if w != h or off + n > len(raw):
            raise ValueError("Invalid installer ICO member")
        result[w or 256] = raw[off:off+n]
    return result


def icon_resources(pe):
    u16 = lambda i: struct.unpack_from("<H", pe, i)[0]
    u32 = lambda i: struct.unpack_from("<I", pe, i)[0]
    coff = 4 + u32(60)
    if pe[coff-4:coff] != b"PE\0\0":
        raise ValueError("Not a PE executable")
    opt = coff + 20
    directory = {0x10b:96, 0x20b:112}[u16(opt)]
    root_rva = u32(opt+directory+16)
    table = opt+u16(coff+16)
    sections = [struct.unpack_from("<IIII", pe, table+i*40+8) for i in range(u16(coff+2))]
    def offset(rva):
        return next(ptr+rva-va for vsize,va,rsize,ptr in sections if va <= rva < va+max(vsize,rsize))
    base = offset(root_rva)
    def children(relative):
        p = base+relative
        n = u16(p+12)+u16(p+14)
        return sorted(struct.unpack_from("<II", pe,p+16+i*8) for i in range(n))
    types = dict(children(0))
    def get(kind):
        result = {}
        for ident, sub in children(types[kind]&0x7fffffff):
            for _, leaf in children(sub&0x7fffffff):
                desc = base+leaf
                start = offset(u32(desc))
                result[ident] = pe[start:start+u32(desc+4)]
        return result
    return get(14), get(3)


def scan(exe, ico, png):
    expected = images(ico.read_bytes())
    groups, resources = icon_resources(exe.read_bytes())
    # Explorer selects the first group in the executable, not an arbitrary matching secondary group.
    group = groups[min(groups)]
    actual = {}
    for e in entries(group, 14):
        w,h,_,_,_,_,n,res = struct.unpack("<BBBBHHIH", e)
        data = resources[res]
        if w != h or n != len(data):
            raise ValueError("Malformed embedded icon")
        actual[w or 256] = data
    if actual != expected or set(actual) != {16,24,32,48,64,128,180,256}:
        raise ValueError("Primary EXE icon group does not match the eight intended artwork sizes")
    size = max(actual)
    dib = actual[size]
    header, w, h, planes, depth = struct.unpack_from("<IiiHH", dib)
    if (header,w,h,planes,depth)!=(40,size,2*size,1,32):
        raise ValueError("Unsupported icon bitmap")
    rgba = bytearray()
    for y in range(size):
        rgba.append(0)
        row = 40+(size-1-y)*size*4
        for x in range(size):
            b,g,r,a=dib[row+4*x:row+4*x+4];rgba.extend((r,g,b,a))
    center_alpha = rgba[(size//2)*(1+4*size) + 1 + (size//2)*4 + 3]
    if rgba[4] != 0 or center_alpha != 255:
        raise ValueError("Missing intended transparent plate corners")
    def chunk(t, data):
        return struct.pack(">I",len(data))+t+data+struct.pack(">I",zlib.crc32(t+data))
    png.parent.mkdir(parents=True, exist_ok=True)
    png.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR",struct.pack(">IIBBBBB",size,size,8,6,0,0,0))
                    + chunk(b"IDAT",zlib.compress(rgba,9)) + chunk(b"IEND",b""))
    print("Verified the primary EXE icon at", sorted(actual), "pixels; PNG from PE resource SHA256",
          hashlib.sha256(png.read_bytes()).hexdigest())


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for key in ["exe","ico","png"]: cli.add_argument(key,type=Path)
    args=cli.parse_args()
    scan(args.exe,args.ico,args.png)
