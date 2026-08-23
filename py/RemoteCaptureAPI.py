# RemoteCapture Python client
# vim:ts=4 sw=4 et:

import json
import socket
import struct
import time

MAGIC = 0x52434150  # 'RCAP'

_HEADER = struct.Struct('<IHHII')  # magic, command, param0, data_size, param1
_META = struct.Struct('<IIIId')    # width, height, frame_number, source_size, time_seconds

CMD_NOP = 0
CMD_CLOSE = 1
CMD_ERROR = 2
CMD_CAPTURE_SCREEN = 256
CMD_RETURN_IMAGE = 257


class CaptureError(Exception):
    """Raised when the game reports a capture failure or the link breaks."""


class CaptureResult:
    """One captured frame plus the metadata needed to line it up with gameplay."""

    __slots__ = ('data', 'width', 'height', 'frame_number', 'time_seconds',
                 'source_width', 'source_height')

    def __init__(self, data, width, height, frame_number, time_seconds,
                 source_width=0, source_height=0):
        self.data = data
        self.width = width
        self.height = height
        self.frame_number = frame_number
        self.time_seconds = time_seconds
        # The game's backbuffer size, before max_size shrank the image.
        # Zero when the game predates the source-size field.
        self.source_width = source_width
        self.source_height = source_height

    def save(self, file_name):
        with open(file_name, 'wb') as fp:
            fp.write(self.data)
        return file_name

    def __len__(self):
        return len(self.data)

    def __repr__(self):
        return 'CaptureResult(%dx%d, frame=%d, %d bytes)' % (
            self.width, self.height, self.frame_number, len(self.data))


class Options:
    def __init__(self, host='localhost', port=10102, timeout=30.0, connect_timeout=None):
        self.host = host
        self.port = port
        self.timeout = timeout
        # None = keep retrying forever, so a script can be started before the game.
        self.connect_timeout = connect_timeout


class CaptureAPI:
    def __init__(self, options=None):
        self.options = options or Options()
        self.sock = None
        self._result_key = 0

    #--------------------------------------------------------------------------

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc_value, traceback):
        self.close()
        return False

    def connect(self):
        """Connect, waiting for the game to come up if it isn't listening yet."""
        if self.sock is not None:
            return self
        deadline = None
        if self.options.connect_timeout is not None:
            deadline = time.monotonic() + self.options.connect_timeout
        while True:
            try:
                sock = socket.create_connection(
                    (self.options.host, self.options.port), timeout=self.options.timeout)
                sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                self.sock = sock
                return self
            except OSError:
                if deadline is not None and time.monotonic() >= deadline:
                    raise CaptureError('could not connect to %s:%d' % (
                        self.options.host, self.options.port))
                time.sleep(0.5)

    def close(self):
        if self.sock is None:
            return
        try:
            self._send(CMD_CLOSE)
        except OSError:
            pass
        try:
            self.sock.close()
        finally:
            self.sock = None

    #--------------------------------------------------------------------------

    def capture_ex(self, format='jpeg', quality=85, max_size=1568, show_ui=True):
        """Capture one frame and return a CaptureResult.

        format    'jpeg' or 'png'
        quality   JPEG quality, 1-100 (ignored for PNG)
        max_size  long-edge cap in pixels; 0 keeps the native resolution
        show_ui   include UMG/HUD/console overlays
        """
        if self.sock is None:
            raise CaptureError('not connected')

        self._result_key = (self._result_key % 0xffffffff) + 1
        key = self._result_key
        payload = json.dumps({
            'format': format,
            'quality': quality,
            'max_size': max_size,
            'show_ui': show_ui,
        }).encode('utf-8')

        self._send(CMD_CAPTURE_SCREEN, param1=key, payload=payload)

        while True:
            command, _param0, param1, body = self._recv()
            if param1 != key:
                continue  # stale reply from an earlier request
            if command == CMD_ERROR:
                raise CaptureError(body.decode('utf-8', 'replace'))
            if command == CMD_RETURN_IMAGE:
                if len(body) < _META.size:
                    raise CaptureError('truncated image payload')
                width, height, frame_number, source_size, time_seconds = _META.unpack_from(body, 0)
                return CaptureResult(body[_META.size:], width, height, frame_number,
                                     time_seconds, source_size & 0xffff, (source_size >> 16) & 0xffff)
            raise CaptureError('unexpected command %d' % command)

    def capture(self, **kwargs):
        """Capture one frame and return the encoded image bytes."""
        return self.capture_ex(**kwargs).data

    def save(self, file_name, **kwargs):
        """Capture one frame and write it to file_name."""
        return self.capture_ex(**kwargs).save(file_name)

    #--------------------------------------------------------------------------

    def _send(self, command, param0=0, param1=0, payload=b''):
        header = _HEADER.pack(MAGIC, command, param0, len(payload), param1)
        self.sock.sendall(header + payload)

    def _recv(self):
        header = self._recv_all(_HEADER.size)
        magic, command, param0, data_size, param1 = _HEADER.unpack(header)
        if magic != MAGIC:
            raise CaptureError('invalid header magic %08x' % magic)
        body = self._recv_all(data_size) if data_size else b''
        return command, param0, param1, body

    def _recv_all(self, size):
        chunks = []
        remaining = size
        while remaining > 0:
            try:
                chunk = self.sock.recv(min(remaining, 65536))
            except socket.timeout:
                raise CaptureError('timed out waiting for the game to reply')
            if not chunk:
                raise CaptureError('connection closed by the game')
            chunks.append(chunk)
            remaining -= len(chunk)
        return b''.join(chunks)
