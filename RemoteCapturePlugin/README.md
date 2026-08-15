# UE5 RemoteCapture Plugin

TCP 経由でゲーム画面をキャプチャし、圧縮画像 (JPEG/PNG) として受け取るプラグインです。
Editor (PIE) とパッケージ版ゲームの両方で動作します。

キャプチャにはエンジンのスクリーンショットパイプラインを使用しているため、
**プレイヤーが見ている画面がそのまま** (UMG / HUD / stat 表示 / コンソール込みで) 取得できます。


## Install 手順

1. Python 3.8 以上をインストールしてパスを通しておきます
2. `RemoteCapturePlugin` フォルダを UE5 Project/Plugins/ 以下にコピーします


## 使い方

ゲーム (PIE またはパッケージ版) を起動した状態で、

```
python Client/py/capture_cli.py -o shot.jpg
```

別 PC 上のゲームを対象にする場合は `--host` を指定します。

```
python Client/py/capture_cli.py --host 192.168.0.10 -o shot.jpg
```


## Python API

```python
from RemoteCaptureAPI import CaptureAPI, Options

with CaptureAPI(Options(host='localhost', port=10102)) as api:
    api.connect()

    # 画像バイナリを取得
    jpeg_bytes = api.capture(format='jpeg', quality=85, max_size=1568)

    # ファイルに保存
    api.save('shot.png', format='png', max_size=0)

    # メタデータ付きで取得
    result = api.capture_ex()
    print(result.width, result.height, result.frame_number)
```

`connect()` はゲーム側の準備ができるまで待機します。そのため先にスクリプトを
起動しておき、あとからゲームを起動することができます。


### capture() / capture_ex() / save() の引数

| 引数        | デフォルト | 内容                                                |
|:------------|:-----------|:----------------------------------------------------|
| `format`    | `'jpeg'`   | `'jpeg'` または `'png'`                             |
| `quality`   | `85`       | JPEG の品質 1〜100 (PNG では無視されます)           |
| `max_size`  | `1568`     | 長辺のピクセル数上限。`0` で無変換                  |
| `show_ui`   | `True`     | UMG / HUD 等のオーバーレイを含めるかどうか          |

`capture_ex()` が返す `CaptureResult` は以下を持ちます。

| 属性             | 内容                                       |
|:-----------------|:-------------------------------------------|
| `data`           | 画像バイナリ (bytes)                       |
| `width`/`height` | 縮小後の画像サイズ                         |
| `frame_number`   | キャプチャしたフレーム番号 (`GFrameNumber`) |
| `time_seconds`   | キャプチャ時刻                             |
| `save(path)`     | ファイルに保存                             |

`frame_number` は「入力を送った後の画面かどうか」を判定するために使えます。
キャプチャ要求は次のフレームで処理されるため、入力の送信直後に取得した画像が
その入力を反映しているとは限りません。


### max_size の目安

LLM に画面を渡す用途では既定の `1568` を推奨します。Claude の vision は世代に
よって扱える解像度が異なり、長辺 1568px であればどの世代でもモデル側での
再縮小が発生しません。UI の文字を読ませたい等で解像度が必要な場合のみ 2576
程度まで上げてください。


## Configuration

DefaultEngine.ini でポート番号や有効/無効を設定できます。

```ini
[RemoteCapturePlugin]
bEnabled=true
Port=10102
IPV=4
```

Shipping ビルドでは既定で **無効** です。有効にするには上記 ini か、
コマンドライン引数 `-remotecapture` を使用してください。

| コマンドライン引数        | 内容                       |
|:--------------------------|:---------------------------|
| `-remotecapture`          | 強制的に有効化             |
| `-noremotecapture`        | 強制的に無効化             |
| `-remotecaptureport=N`    | ポート番号を指定           |


## トラブルシューティング

キャプチャ要求の流れをログに出すには、起動時に以下を指定します。

```
-LogCmds="LogRemoteCapturePlugin Verbose"
```

要求の受付・キャプチャ開始・フレーム取得・エンコード結果が出力されます。

クライアント側は 15 秒でタイムアウトし `CaptureError` を送出します。ゲームが
応答しない場合でもハングはせず、必ずエラーが返ります。


## マルチセッション

複数の Client が同時に接続してキャプチャを要求できます。要求はゲームスレッドで
順に処理されるため、1 フレームにつき 1 枚が上限です。


## プロトコル

16 バイトのヘッダに続けて可変長のペイロードを送受信します。

```
struct FDataHeader {
    uint32  Magic;      // 0x52434150 'RCAP'
    uint16  Command;
    uint16  Param0;
    uint32  DataSize;
    uint32  Param1;     // ResultKey
};
```

| Command              | 方向          | ペイロード                          |
|:---------------------|:--------------|:------------------------------------|
| `CMD_CAPTURE_SCREEN` | Client → Game | リクエスト JSON (省略可)            |
| `CMD_RETURN_IMAGE`   | Game → Client | `FImageMeta` (24byte) + 画像バイナリ |
| `CMD_ERROR`          | Game → Client | UTF-8 のエラーメッセージ            |
| `CMD_CLOSE`          | Client → Game | なし                                |

リクエスト JSON は以下の形式です。すべてのフィールドが省略可能です。

```json
{ "format": "jpeg", "quality": 85, "max_size": 1568, "show_ui": true }
```


## 実装メモ

処理は以下のスレッドに分かれています。

```
socket thread : CMD_CAPTURE_SCREEN 受信 → FCaptureDispatcher::Enqueue()
      ↓
game thread   : FTSTicker で取り出し → FScreenshotRequest::RequestScreenshot()
      ↓ 次フレーム
game thread   : OnScreenshotCaptured → ピクセルをコピーしてワーカーへ
      ↓
worker thread : FImageUtils::ImageResize + CompressImage
      ↓
socket thread : ヘッダ + 画像を送信
```

リサイズと圧縮をゲームスレッドで行うと 4K PNG で 100ms を超えるヒッチが出るため、
必ずワーカースレッドで処理しています。

キャプチャ方式は `ICaptureBackend` で抽象化してあります。連続ストリーミングが
必要になった場合は、`FSlateRenderer::OnBackBufferReadyToPresent` + 非同期 GPU
リードバック (`FRHIGPUTextureReadback`) を使うバックエンドに差し替えられます。
