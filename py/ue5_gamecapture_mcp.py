# RemoteCapture Python client
# vim:ts=4 sw=4 et:

import json
import base64
import argparse

from mcp.server import MCPServer
from mcp.server.mcpserver import Image

from RemoteCaptureAPI import CaptureAPI, Options

mcp= MCPServer('ue5-game-capture-mcp')

_Args= None

_DEFAULT_PORT=14102
_DEFAULT_HOST='0.0.0.0'


@mcp.tool()
async def ue5_game_capture():
    """
        Capture one frame and return the encoded image data.
    """
    with CaptureAPI(Options(host=_Args.host, port=_Args.port)) as api:
        api.connect()
        image_data= api.capture(format=_Args.format, quality=80, max_size=1568)
        with open('output.jpeg','wb') as fo:
            fo.write(image_data)
    return  Image(data=image_data, format=_Args.format)

async def runtest():
    await ue5_game_capture()

if __name__=='__main__':
    parser = argparse.ArgumentParser(description='Capture the UE5 game screen over TCP.')
    parser.add_argument('--host', default='localhost')
    parser.add_argument('--port', type=int, default=10102)
    parser.add_argument('--format', choices=['jpeg', 'png'], default='jpeg', help='default: inferred from the output extension')
    parser.add_argument('--mode', choices=['stdio', 'http'], default='stduio')
    _Args = parser.parse_args(None)
    if _Args.mode == 'http':
        mcp.run(transport='streamable-http', host=_DEFAULT_HOST, port=_DEFAULT_PORT, json_response=True, stateless_http=True)
    else:
        mcp.run()


