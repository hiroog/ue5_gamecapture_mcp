# UE5 gamecapture mcp


UE5 Project のゲーム画面(静止画)をキャプチャして返すだけの mcp。

Editor 画面はキャプチャ出来ません。
公式 MCP を使用してください。

利用時は必ずゲームをプレイ開始しておく必要があります。
ビルドしたパッケージバイナリでも動作します。
Windows 以外未確認。


## 使い方

### (1) Plugin の準備

RemoteCapturePlugin フォルダをそのまま UE5 Project の Plugins の中に入れてください。
バイナリがないので C++ プロジェクトでビルドしてください。

Config/DefaultEngine.ini で有効化します。

```ini
[RemoteCapturePlugin]
bEnabled=true
Port=10102
```


### (2) MCP の設定

LLM Client 側の設定例

```json
{
  "mcpServers": {
    "ue5-gamecapture": {
      "command": "uv",
      "args": [
        "run",
        "--directory", "<install-path>/py/ue5_gamecaptur_mcp",
        "py/ue5_gamecapture_mcp.py"
      ]
    }
  }
}
```


### http mode について

http mode でも起動できます。
先にコマンドラインから MCP サーバーを起動しておきます。

```
uv run py/ue5_gamecapture_mcp --mode http
```

LLM Client 側の設定例

```json
{
  "mcpServers": {
    "ue5-gamecapture": {
      "url": "http://localhost:14102/mcp"
    }
  }
}
```



