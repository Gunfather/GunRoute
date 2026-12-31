import struct, sys, os

png = sys.argv[1]
ico = sys.argv[2]
data = open(png, 'rb').read()
assert data[:8] == b'\x89PNG\r\n\x1a\n', 'not a png'
w, h = struct.unpack('>II', data[16:24])
bw = 0 if w >= 256 else w
bh = 0 if h >= 256 else h
with open(ico, 'wb') as f:
    f.write(struct.pack('<HHH', 0, 1, 1))
    f.write(struct.pack('<BBBBHHII', bw, bh, 0, 0, 1, 32, len(data), 22))
    f.write(data)
print('ico ok', ico, len(data))
