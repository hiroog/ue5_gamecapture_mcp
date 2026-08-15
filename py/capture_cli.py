# RemoteCapture command line client
# vim:ts=4 sw=4 et:
#
#   python capture_cli.py -o shot.jpg
#   python capture_cli.py --host 192.168.0.10 --format png --max-size 0 -o full.png
#   python capture_cli.py --count 10 --interval 0.5 -o frames/shot.jpg

import argparse
import os
import sys
import time

from RemoteCaptureAPI import CaptureAPI, CaptureError, Options


def numbered_name(file_name, index, total):
    if total <= 1:
        return file_name
    root, ext = os.path.splitext(file_name)
    return '%s_%04d%s' % (root, index, ext)


def main(argv=None):
    parser = argparse.ArgumentParser(description='Capture the UE5 game screen over TCP.')
    parser.add_argument('--host', default='localhost')
    parser.add_argument('--port', type=int, default=10102)
    parser.add_argument('-o', '--output', default='capture.jpg', help='output file name')
    parser.add_argument('--format', choices=['jpeg', 'png'], default=None,
                        help='default: inferred from the output extension')
    parser.add_argument('--quality', type=int, default=85, help='JPEG quality 1-100')
    parser.add_argument('--max-size', type=int, default=1568,
                        help='long-edge cap in pixels, 0 for native resolution')
    parser.add_argument('--no-ui', action='store_true', help='exclude UMG/HUD overlays')
    parser.add_argument('--count', type=int, default=1, help='number of frames to capture')
    parser.add_argument('--interval', type=float, default=0.0, help='seconds between frames')
    parser.add_argument('--connect-timeout', type=float, default=None,
                        help='give up connecting after N seconds (default: wait forever)')
    args = parser.parse_args(argv)

    image_format = args.format
    if image_format is None:
        image_format = 'png' if args.output.lower().endswith('.png') else 'jpeg'

    directory = os.path.dirname(args.output)
    if directory:
        os.makedirs(directory, exist_ok=True)

    options = Options(host=args.host, port=args.port, connect_timeout=args.connect_timeout)
    try:
        with CaptureAPI(options) as api:
            api.connect()
            for index in range(args.count):
                if index and args.interval > 0.0:
                    time.sleep(args.interval)
                result = api.capture_ex(
                    format=image_format,
                    quality=args.quality,
                    max_size=args.max_size,
                    show_ui=not args.no_ui,
                )
                name = numbered_name(args.output, index, args.count)
                result.save(name)
                print('%s  %dx%d  frame=%d  %d bytes' % (
                    name, result.width, result.height, result.frame_number, len(result)))
    except CaptureError as error:
        print('error: %s' % error, file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
