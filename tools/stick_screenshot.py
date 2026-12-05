"""
Save a screenshot of the StickS3's screen as a PNG, over USB.

Handy while making lock visuals (firmware/src/visuals/): you see exactly what
the stick draws without holding a camera to it.

Usage:
    python tools/stick_screenshot.py COM4 shot.png          # one screenshot
    python tools/stick_screenshot.py COM4 shot.png --lock   # toggle the lock first
    python tools/stick_screenshot.py COM4 shot.png --count 4 --interval 0.3

Needs pyserial (pip install pyserial). PlatformIO's own Python already has it:
    ~/.platformio/penv/Scripts/python tools/stick_screenshot.py COM4 shot.png

The port is opened without toggling DTR/RTS, so the stick does not reboot.
"""

import argparse
import os
import struct
import sys
import time
import zlib

import serial


def write_png(path, width, height, rgb):
    """Minimal PNG writer (no Pillow needed). rgb = bytes, 3 per pixel."""
    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xFFFFFFFF)
    rows = b''.join(b'\x00' + rgb[y * width * 3:(y + 1) * width * 3] for y in range(height))
    png = b'\x89PNG\r\n\x1a\n'
    png += chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(rows, 9))
    png += chunk(b'IEND', b'')
    with open(path, 'wb') as f:
        f.write(png)


def rgb565_to_rgb(raw):
    out = bytearray(len(raw) // 2 * 3)
    for i in range(len(raw) // 2):
        v = (raw[2 * i] << 8) | raw[2 * i + 1]          # big-endian, as the canvas stores it
        r, g, b = (v >> 11) & 0x1F, (v >> 5) & 0x3F, v & 0x1F
        out[3 * i] = (r << 3) | (r >> 2)
        out[3 * i + 1] = (g << 2) | (g >> 4)
        out[3 * i + 2] = (b << 3) | (b >> 2)
    return bytes(out)


def read_for(port, seconds, stop=None):
    """Read everything for up to `seconds`; return early once `stop` shows up."""
    buf = bytearray()
    end = time.time() + seconds
    while time.time() < end:
        buf += port.read(port.in_waiting or 1)
        if stop and stop in buf[-64:]:
            break
    return bytes(buf)


MAGIC = bytes([0xA5, 0x5A])   # start of a row frame
NEWLINE = bytes([10])


def parse_rows(data, width, height, rows):
    """Find row frames (A5 5A, row, pixels, sum) and keep the ones whose sum checks out."""
    row_bytes = width * 2
    frame = 4 + row_bytes + 2
    k = data.find(MAGIC)
    while 0 <= k <= len(data) - frame:
        y = data[k + 2] | (data[k + 3] << 8)
        payload = data[k + 4:k + 4 + row_bytes]
        cs = data[k + 4 + row_bytes] | (data[k + 5 + row_bytes] << 8)
        if y < height and (sum(payload) & 0xFFFF) == cs:
            rows[y] = payload
            k = data.find(MAGIC, k + frame)
        else:
            k = data.find(MAGIC, k + 1)


def screenshot(port, path, retries=20):
    port.reset_input_buffer()
    port.write(b's')
    data = read_for(port, 6.0, stop=b'[shot] END')
    i = data.find(b'[shot] BEGIN ')
    if i < 0:
        raise TimeoutError('no answer from the stick (is the firmware up to date?)')
    line_end = data.index(NEWLINE, i)
    width, height = (int(v) for v in data[i + 13:line_end].split())
    rows = {}
    parse_rows(data[line_end + 1:], width, height, rows)
    for _ in range(retries):
        missing = [y for y in range(height) if y not in rows]
        if not missing:
            break
        for y in missing:
            port.write(bytes([ord('r'), y & 0xFF, y >> 8]))
        parse_rows(read_for(port, 2.0, stop=b'[shot] END'), width, height, rows)
    missing = [y for y in range(height) if y not in rows]
    if missing:
        raise TimeoutError('{} rows never arrived intact'.format(len(missing)))
    write_png(path, width, height, rgb565_to_rgb(b''.join(rows[y] for y in range(height))))
    print('saved', path, '({}x{})'.format(width, height))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('port', help='serial port, e.g. COM4 or /dev/ttyACM0')
    ap.add_argument('out', help='output PNG path')
    ap.add_argument('--lock', action='store_true', help='toggle the recalibration lock before the screenshot')
    ap.add_argument('--wait', type=float, default=1.0, help='seconds to wait after --lock (default 1)')
    ap.add_argument('--count', type=int, default=1, help='number of screenshots (adds _0, _1... to the name)')
    ap.add_argument('--interval', type=float, default=0.5, help='seconds between screenshots')
    args = ap.parse_args()

    port = serial.Serial()
    port.port = args.port
    port.baudrate = 115200
    port.dtr = False
    port.rts = False
    port.timeout = 0.05
    port.open()
    try:
        port.set_buffer_size(rx_size=1 << 20)   # Windows: bigger receive buffer
    except Exception:
        pass
    time.sleep(0.5)   # let the USB link settle before the first command
    try:
        if args.lock:
            port.write(b'l')
            time.sleep(args.wait)
        base, ext = os.path.splitext(args.out)
        for i in range(args.count):
            path = args.out if args.count == 1 else '{}_{}{}'.format(base, i, ext or '.png')
            screenshot(port, path)
            if i + 1 < args.count:
                time.sleep(args.interval)
    finally:
        port.close()


if __name__ == '__main__':
    sys.exit(main())
