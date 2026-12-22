# Light Gift v0.01 — ロウソクの揺らぎを離れたハロゲンへ

ロウソクの明るさの波形だけを送り、離れた場所のハロゲンをリアルタイムでゆらゆらさせて、家族と温もりを共有するための試作です。

**2026-12-22 実機確認済み**：炎の揺らぎに少し遅れてハロゲンが追従し、炎を吹き消すとハロゲンも暗転することを動画で確認しました。

## 構成

- **送信側 `sender/`**：AtomS3R＋Unit Light U021。U021のアナログ出力（Grove白線）をG1で読みます。U021は明るいほど値が小さくなります。
  - 200Hzで読み、低域通過（τ=0.053秒、約3Hz）で0.5〜3Hzの揺れを取り出します。
  - 20秒の基準値で正規化し、デューティ20〜45%（中心32.5%）に写して、ESP-NOWで50Hz送信します。
  - 炎が消えて値が4095付近に張り付いたら、0%を送ります。
- **受信側 `receiver/`**：ATOM LITE＋Atomic PWM Base＋ハロゲン12V10W 1灯。
  - PWMはG22（動作確認済み）、10kHz・10bit、上限50%。
  - 起動時はデューティ0。ボタン（G39）で自己テストを行い、終わると送信側の波形に追従します。自己テストは、5秒待機→1秒で30%までソフトスタート→5%刻みで5〜50%→疑似揺らぎ30秒→3秒で消灯、の順です。追従中にボタンを押すと、自己テストをやり直します。
  - 受信が2秒途絶えると、2秒かけて消灯します（フェイルセーフ）。
  - 明るさの変化は、上昇60%/秒・下降120%/秒までに制限しています。
- **通信**：ESP-NOWのブロードキャスト（チャンネル1固定、1パケット14バイト、ルーター不要）。同じ部屋の中を想定しています。
  - 暗号化はしていません。近くの機器が同じ形式のパケットを送ると、ハロゲンを上限50%まで動かせます。

## 配線

### 送信側
- U021をGroveケーブルでAtomS3RのHY2.0-4Pへ。白=G1（アナログ）、黄=G2（未使用）、赤=5V、黒=GND。
- U021の受光面を炎に向け、横に約10cm離します。ケーブルは炎から離します。
- ハロゲンの光がU021に入らない位置に置きます。入ると、ハロゲンが自分の光を追って揺れることがあります。

### 受信側
- ATOM LITEをAtomic PWM Baseに差し込みます。
- **ターミナル（実物で確認）**：左から `OUT｜12V-24V｜12V-24V｜GND`。真ん中の2ピンは、どちらも+12Vです。

| つなぐもの | 行き先 |
|---|---|
| DCジャック端子台の⊕ | 12V-24V |
| DCジャック端子台の⊖ | GND |
| ハロゲンソケットのリード線（1本目） | OUT |
| ハロゲンソケットのリード線（2本目） | 12V-24V |

- 極性はテスターで確かめてください。ターミナルの表示が読めなければ通電しないでください。

## 安全上の注意

- ハロゲンは**1灯だけ**。2灯の並列はしないでください。12V10Wは点灯中に約0.83A、冷えた状態の突入電流は理論上約8Aになります。
- **ソフトスタートを外さないでください**（受信側の変化率制限）。
- **USBと12Vを同時につながないでください。** 書き込みはUSBだけで行い、USBを外してから12Vをつなぎます。
- **点灯中・火をつけている間は離れないでください。** 異常があれば、アダプタ側で12Vを切ります。
- ハロゲンの**石英管に素手で触らないでください**。点灯中・消灯直後は石英管もソケットも高温です。
- ハロゲンとロウソクは、不燃の台の上で使います。周りに燃えやすい物を置かないでください。
- 初めて通電するときは、ボタンを押す前にハロゲンが点かないこと、異臭・発熱がないことを確かめてください。

## 書き込み（PlatformIO）

```bash
cd sender   && pio run -t upload   # 送信側（AtomS3R）
cd receiver && pio run -t upload   # 受信側（ATOM LITE）。12Vは外しておく
```

- 送信側は、シリアル115200で `raw_f` / `baseline` / `duty` を500msごとに表示します。
- 送信側の `platformio.ini` にある `-DARDUINO_USB_CDC_ON_BOOT=1` と `-DARDUINO_USB_MODE=1` は、この表示をUSBに出すための設定です。2026-12-22の書き込み時に追加しました。

## テスト

`host_test/` は、マッピング・低域通過・変化率制限・フェイルセーフ・疑似波形・パケットサイズの単体テストです（PC上、g++）。結果は `host_test/test_result.txt` にあります。

```bash
cd host_test && g++ -std=c++17 test_logic.cpp -o test_logic && ./test_logic
```

## 確認状況（2026-12-22）

- 確認済み：両方への書き込み、受信側の起動時デューティ0、ボタンでのハロゲン点灯、ESP-NOWでの追従と吹き消し時の暗転（動画）
- 未確認：ハロゲンの光がU021に回り込む影響の切り分け、長時間点灯での発熱、深い調光を続けたときのハロゲンの黒化
- マッピングの係数（160）と範囲（20〜45%）は、2026-12-20の実測から決めた推定値です。見え方に合わせて調整してください。

## 参考資料

- Atomic PWM Base（対応機種、12〜24V、最大12V@100W、DC-DC内蔵）: https://docs.m5stack.com/en/atom/Atomic_PWM_Base
- Atomic PWM Base の Arduino例（PWM 10kHz・10bit）: https://docs.m5stack.com/en/arduino/projects/atomic/atomic_pwm_base
- ATOM LITE（底面ピン、ボタン）: https://docs.m5stack.com/en/core/Atom-Lite
- AtomS3R: https://docs.m5stack.com/en/core/AtomS3R
- Unit Light U021: https://docs.m5stack.com/en/unit/Unit_Light
- ESP-NOW（Arduino-ESP32）: https://docs.espressif.com/projects/arduino-esp32/en/latest/libraries/espnow.html
- LEDC APIの変更（core 3.0）: https://docs.espressif.com/projects/arduino-esp32/en/latest/migration_guides/2.x_to_3.0.html
- `platformio.ini` は espressif32@6.7.0（Arduino 2.x系）に固定しています。コードは `ESP_ARDUINO_VERSION` で2.x/3.xの両方に対応しています。

## ライセンス

MIT License（著作権者 tsukurugakari）。全文は [LICENSE](LICENSE)。
