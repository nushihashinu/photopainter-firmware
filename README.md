# PhotoPainter 0時自動更新

Waveshare ESP32-S3-PhotoPainter（SKU 32408、N16R8）用の ESP-IDF v5.5.2 プロジェクト。設計書.md は原文のままです。

1. [Windows での準備と書き込み](書き込み手順書.md) で環境を作り、wifi.py で非公開の設定を作成します。
2. **書き込み前に** [復旧手順書](復旧手順書.md) の1〜3で公式版とバックアップを確保します。確認できない場合は書き込まないでください。
3. [テスト手順書](テスト手順書.md) で初期値の3分起床を確認後、PhotoPainter の待ち時間を 0 にしてビルド・書き込みし直します。

## 動作

- 電源投入・RTC アラーム・休止中の BOOT 短押しで、Wi-Fi 接続後に ntp.nict.jp と時刻同期します。外付け時計も JST です。同期失敗時は有効な RTC 時刻を使い、両方無効なら取得を見送ります。
- [固定 URL](https://raw.githubusercontent.com/nushihashinu/muse-daily/main/today.bmp) から HTTPS で取得します。480×800、非圧縮24ビット BMP、黒・白・赤・黄・青・緑の純色に限定し、上下どちらの格納順にも対応。拡張ヘッダーは標準に加えて4096バイトまで。全データを外部 RAM に受けて検証した後にだけ、800×480 のパネルへ回転して転送します。
- 成功時は次の日本時間0時（テスト時は指定分後）、失敗時は初回10分後、続く失敗では1時間後に再試行します。手動での再取得も1回の試行に数えます。描画開始後の機器故障・電源断では前の画像を保証できません。
- [公式回路図](https://files.waveshare.com/wiki/ESP32-S3-PhotoPainter/ESP32-S3-PhotoPainter-Schematic.pdf) に基づき GPIO6 の RTC 割り込みと GPIO0 の BOOT で深いスリープを解除します。[同機種の公開作例の記録](https://github.com/Lissors/tintenklecks/blob/0b9a1f9311b49daa9b82b79795e6706e360ec1fc/rtc.ino) には GPIO6 に割り込みが届かない例があり、内蔵タイマーを併用しています。RTC 不調時は内蔵タイマー単独となり、時刻精度は下がります。
- 実機の USB 書き込み・復旧、割り込み、通信、表示方向、充電判定、休止電流は実地確認が必要です。Wi-Fi の実値や書き込み用の設定済みバイナリは同梱していません。

## 実装の出典

| ファイル | ベースと変更内容 |
|---|---|
| main/panel.c | [Waveshare EPD_7in3e.c](https://github.com/waveshareteam/e-Paper/blob/master/RaspberryPi_JetsonNano/c/lib/e-Paper/EPD_7in3e.c) の初期化・更新・休止手順を ESP-IDF SPI に移植。BUSY 待ちに上限を追加。許諾文はファイル冒頭に保持 |
| main/board.c | [Zephyr PCF85063A](https://github.com/zephyrproject-rtos/zephyr/blob/main/drivers/rtc/rtc_pcf85063a.c) の日時変換とアラーム設定を ESP-IDF I²C 用に改変。Apache-2.0、LICENSE-RTC.txt 参照。[NXP アラーム仕様](https://docs.nxp.com/bundle/PCF85063A/page/topics/alarm_function.html) |
| main/board.c の電源制御 | [公式サンプル同梱 XPowers](https://github.com/waveshareteam/ESP32-S3-PhotoPainter/blob/08e9883be03674ac78965ac3ee614bc80014cb23/01_Example/xiaozhi-esp32/components/pmicpower/src/XPowersAXP2101.tpp) のレジスター定義と判定条件を参照。AXP2101 の ALDO4 をパネル用に制御。充電電流や終止電圧は変更しません |
