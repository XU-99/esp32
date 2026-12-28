#!/usr/bin/env python3
"""Read the target board's serial output without changing its configuration."""

import argparse
import os
import select
import termios
import time
import tty

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--port', default='/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_48:CA:43:A4:CA:88-if00')
parser.add_argument('--seconds', type=int, default=60)
args = parser.parse_args()
if args.seconds <= 0:
    parser.error('--seconds must be positive')

# Native USB-JTAG uses DTR/RTS transitions to reset the chip. Avoid serial
# helpers that change these lines on open, and disable line changes on close.
descriptor = os.open(args.port, os.O_RDONLY | os.O_NOCTTY | os.O_NONBLOCK)
try:
    tty.setraw(descriptor, termios.TCSANOW)
    attributes = termios.tcgetattr(descriptor)
    attributes[2] = (attributes[2] | termios.CLOCAL | termios.CREAD) & ~termios.HUPCL
    attributes[4] = attributes[5] = termios.B115200
    termios.tcsetattr(descriptor, termios.TCSANOW, attributes)
    deadline = time.monotonic() + args.seconds
    pending = b''
    while time.monotonic() < deadline:
        if not select.select([descriptor], [], [], 0.2)[0]:
            continue
        chunk = os.read(descriptor, 4096)
        if not chunk:
            raise SystemExit('USB serial device disconnected')
        pending += chunk
        while b'\n' in pending:
            line, pending = pending.split(b'\n', 1)
            print(line.decode('utf-8', 'replace').rstrip(), flush=True)
        if len(pending) > 8192:
            print(pending.decode('utf-8', 'replace'), end='', flush=True)
            pending = b''
finally:
    os.close(descriptor)
