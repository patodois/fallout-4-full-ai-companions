# Makes the empty SWF (AS3, 1280x720, 60 frames per second) the text box uses as its stage. usage: python empty_swf.py output.swf
import struct, sys


def rect(width, height):
    bits = max(width, height).bit_length() + 1
    text = format(bits, "05b") + "".join(format(v, "0%db" % bits) for v in (0, width, 0, height))
    text += "0" * (-len(text) % 8)
    return bytes(int(text[i:i + 8], 2) for i in range(0, len(text), 8))


def tag(code, data=b""):
    return struct.pack("<H", code << 6 | len(data)) + data


body = rect(1280 * 20, 720 * 20) + struct.pack("<HH", 60 << 8, 1) + tag(69, struct.pack("<I", 8)) + tag(9, b"\0\0\0") + tag(1) + tag(0)
with open(sys.argv[1], "wb") as f:
    f.write(b"FWS" + bytes([11]) + struct.pack("<I", len(body) + 8) + body)
