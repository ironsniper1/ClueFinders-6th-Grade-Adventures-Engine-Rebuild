"""Lists a player's file: dat.py user1.dat"""
import sys, struct
d = open(sys.argv[1], 'rb').read()
n = struct.unpack_from('<i', d)[0]
for i in range(n):
    s = d[4 + i * 68:][:68]
    name = s[:32].split(b'\0')[0].decode('latin1')
    if name != 'empty': print(name, repr(s[32:64].rstrip(b'\0'))[1:])
