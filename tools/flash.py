"""First-install helper. Existing installations should use app-only OTA instead."""
import argparse
import subprocess
import sys
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--port', required=True, help='Actual serial port, e.g. COM5. Never assume the README example COM6 is yours.')
parser.add_argument('--image', required=True, type=Path)
parser.add_argument('--first-install', action='store_true', help='Acknowledge that the full flash image resets existing configuration.')
args = parser.parse_args()
if not args.first_install:
    parser.error('Use --first-install only for first setup or an intentional full reset. Use the OTA app image to preserve settings.')
data = args.image.read_bytes()
if len(data) != 0x1000000 or data[0] != 0xE9 or 'FACTORY_USB' not in args.image.name:
    parser.error('Expected the 16 MB ESP32-S3 N16R8 FACTORY_USB release image.')
subprocess.run([sys.executable, '-m', 'esptool', '--chip', 'esp32s3', '--port', args.port,
                '--baud', '460800', 'write-flash', '0x0', str(args.image)], check=True)
