# stackchan-muse

Stack-chan (M5Stack CoreS3) を Muse ガジェットとして動かすための拡張。
上流の [muse-gadget-sdk](https://github.com/facebookincubator/muse-gadget-sdk) は直接編集せず、
このリポジトリの内容を `tools/apply.sh` で SDK のクローンへ反映してビルドする。

## 構成
- `avatar/muse_pixel.c` ... ｽﾀｯｸﾁｬﾝ風アバターのレンダラ（SDK の `components/muse/avatar/` へコピー。上流側では gitignore 対象）
- `components/stackchan_hw/` ... サーボ・LED・頭タッチのドライバ（ESP-IDF コンポーネント）
- `components/stackchan_tts/` ... Google Cloud TTS、または TTS Quest（VOICEVOX、ずんだもん）による読み上げ
- `patches/` ... SDK への最小パッチ（`0001` 追加 sdkconfig、`0002` Google TTS を SDK 公式の `muse_tts` プロバイダに載せる、`0003` サーボ・LED のコマンド、`0004` `stackchan.say`、`0005` say の声指定、`0006` CoreS3 の 3D アバターとハート・波の演出、`0007` なでなで発話の ask ターン、`0008` 設定の Sound に声の切り替え（ずんだもん／Google））。SDK を上げてパッチが当たらなくなったら `tools/make-*-patch.py` で作り直す。古いビルドの sdkconfig が新しい SDK と矛盾したら、`build-muse-m5stack-cores3-stackchan/sdkconfig` を消して作り直す
- `sdkconfig.stackchan` ... CoreS3 向けの追加 sdkconfig
- `tools/apply.sh` / `tools/build.sh` ... 反映とビルド（WSL）。`apply.sh` は SDK のクローンを `SDK_REF`（既定 `stackchan/base`）へ強制的に合わせてからパッチを当てる。SDK に直接加えた変更は消える
- `tools/flash.ps1` ... ビルド → 書き込みを1コマンドで行う（Windows）
- `tools/make-tts-patch.py` / `tools/make-hw-patch.py` / `tools/make-say-patch.py` / `tools/make-ask-patch.py` / `tools/make-3d-cores3-patch.py` / `tools/make-say-voice-patch.py` ... `patches/0002` / `0003` / `0004` / `0005` / `0006` / `0007` の再生成
- `build-out/` ... ビルド成果物（gitignore 対象）

## 前提
- ESP-IDF **v6.0.3**（WSL2 Ubuntu に導入）
- SDK トークン（gadgets.muse.ai）と利用規約への同意
- `muse-gadget-sdk` を clone 済み（既定は隣のディレクトリ。`SDK_DIR` で変更可。WSL では `~/muse-gadget-sdk` を推奨）
- SDK 側のブランチ `stackchan/base`: 3D アバターの PR #513（`refs/pull/513/head`）に最新の上流 `main` を合わせたもの。`apply.sh` はこのブランチを前提にする。フォーク https://github.com/hfujikawa77/muse-gadget-sdk にあるので、SDK は上流ではなくこのフォークを clone する（`git clone https://github.com/hfujikawa77/muse-gadget-sdk`）。新しい上流を取り込むときは、上流をリモートに加え（`git remote add upstream https://github.com/facebookincubator/muse-gadget-sdk`）、`stackchan/base` に上流 `main` をマージしてフォークへ push してから、パッチを作り直す

## 使い方（WSL2 + Windows）
ビルドは WSL2、書き込みは Windows の COM ポートから行う（usbipd・管理者権限は不要）。

### WSL 側の準備（初回のみ）
- ESP-IDF v6.0.3 を `~/esp/esp-idf-v6` に導入（`install.sh esp32s3`）
- `~/muse-gadget-sdk`（上流のクローン）と `~/stackchan-muse`（このリポジトリ）を clone
- SDK は /mnt/c ではなく WSL のネイティブ領域に置く（速く、OneDrive 同期とも干渉しない）

### ビルド + 書き込み（1コマンド）
```powershell
.\tools\flash.ps1                # WSL でビルド → build-out/ にコピー → COM7 へ書き込み
.\tools\flash.ps1 -NoBuild       # 前回のビルドをそのまま書き込む
.\tools\flash.ps1 -Port COM5     # ポート指定
```
- WSL 内で `git pull` してからビルドするので、Windows 側の変更は先にコミットしておく
- シリアルモニタを開いたままだと書き込みに失敗する。先に閉じる
- 接続できないときは RST ボタンを約3秒（緑 LED が点くまで）押してブートローダーに入れる
- 書き込み後もトークン・ペアリングは NVS に残る
- PlatformIO 同梱の esptool は古く、オプションはアンダースコア形式（`default_reset` / `write_flash`）

### 手動でビルドだけ行う場合（WSL）
```sh
. ~/esp/esp-idf-v6/export.sh
SDK_DIR=~/muse-gadget-sdk ~/stackchan-muse/tools/build.sh build
```
出力: `~/muse-gadget-sdk/esp32/build-muse-m5stack-cores3-stackchan/`

## SDK トークンの設定（初回）
トークンは gadgets.muse.ai で取得する。**チャットやリポジトリに貼らない。** デバイスのシリアルコンソールへ、LF 付き1行で送る（端末の Enter は CR のみで効かないことがある）:
```powershell
python -c "import serial,getpass,time; t=getpass.getpass('token: '); s=serial.Serial('COM7',115200); s.write(('>sdk_token='+t+'\n').encode()); time.sleep(2); print(s.read(1500).decode(errors='replace'))"
```
`@sdk_token ok` で再起動する。そのあと Muse アプリ（設定 → デバイス → Developer mode）で `MuseGadget-XXXXXX` をペアリング。

## 使い方（Stack-chan）
- 返事の音声: Google Cloud Text-to-Speech、またはずんだもん（TTS Quest）で読み上げる（`components/stackchan_tts` + `patches/0002`、切り替えは「ずんだもんの声」の節）
  - PWR を**長押し**して話しかける → 返事の文章を MP3 にして再生
  - 失敗・待ちすぎ（Google 12 秒、ずんだもんはキーありで 25 秒・なしで 60 秒）のときは、従来どおり画面のテキストのみ
- 3D アバターの大きさは `tools/make-3d-cores3-patch.py` の `AVATAR_PX`（現在 280。画面の高さ 240 より大きく、少し欠ける）。変えたらパッチ 0006 を作り直す
- 聞いている間の画面の橙の枠は、上流の進捗リングの表示（このリポジトリの変更ではない）
- 対象は Stack-chan（CoreS3、ESP32-S3）のみ。M5Stack Core2（ESP32）には焼けない（チップもピン配置も違う。Core2 は別プロジェクトで扱う）
- `sdkconfig.stackchan` で `CONFIG_MUSE_REALTIME_VOICE=y`（ライブ音声通話、実験的）も有効化済み。PWR の短いタップで開始するが、動作は未確認

## Google TTS の設定
Cloud Text-to-Speech API を有効にした API キーを、シリアルから NVS に保存する（キーはリポジトリ・ビルドに入らない。チャットにも貼らない）:
```powershell
python -c "import serial,getpass,time; k=getpass.getpass('tts key: '); s=serial.Serial('COM7',115200); s.write(('>tts_key='+k+'\n').encode()); time.sleep(2); print(s.read(1500).decode(errors='replace'))"
```
`@tts_key ok` で保存済み（再起動不要）。声は `>tts_voice=ja-JP-Neural2-C` のように変更できる（既定 `ja-JP-Neural2-B`）。キーの消去は `>tts_key=`。

遅延対策として、Google への接続を保持し、PWR 押下時に直近 5 秒以内に使っていなければ先に接続を温める（prewarm）。最初のチャンクは短く切って再生を早める。チャンクごとの Wi-Fi RSSI がログに出る。

## ずんだもんの声（TTS Quest / VOICEVOX）
Google の代わりに、TTS Quest（https://tts.quest/ 、VOICEVOX の Web API）で読み上げられる。既定の話者は 3（ずんだもん ノーマル）。

**切り替え**（次の返事から効く。設定は本体の NVS に保存され、Google 側のキーは消えない）
- 設定画面: Settings → Sound の `Zundamon voice` スイッチ（オン: ずんだもん、オフ: Google。`patches/0008`）
- シリアル: `>tts_engine=quest`（ずんだもん）／ `>tts_engine=google`（Google に戻す。空でも google）

**API キー（任意だが、あったほうが速い）**
- キーなし: 使えるが、リクエスト間隔の制限（約 10〜14 秒）があり、最初の音声まで 30 秒前後かかる。
- キーあり: 最初の音声まで 2〜3 秒。1 文字 1 ポイントで、毎日 9:00（日本時間）にリセット。
- 取得方法: https://su-shiki.com/api/ の案内に従い、そこにあるキー登録用の Google フォーム（VOICEVOX の利用規約に同意して申し込む）でキーを登録する。登録後、キーの有効性は `https://api.tts.quest/v3/key/points?key=<キー>` で確認できる（`isApiKeyValid` が true なら有効）。
- 注意: フォーム登録後に表示される「回答を編集」の URL は**公開しない**（キーを上書きできてしまう）。キー自体も、リポジトリ・ビルド・チャットに入れない。

キーはシリアルから NVS に保存する（PC 側で入力するので画面に出ない）:
```powershell
$k = Read-Host -AsSecureString "tts quest key"; $k = [Runtime.InteropServices.Marshal]::PtrToStringAuto([Runtime.InteropServices.Marshal]::SecureStringToBSTR($k))
$s = New-Object System.IO.Ports.SerialPort COM7,115200; $s.Encoding = [System.Text.Encoding]::UTF8; $s.Open()
$s.WriteLine(">tts_quest_key=$k"); Start-Sleep 2; $s.ReadExisting(); $s.Close()
```
`@tts_quest_key ok` で保存済み。消去は `>tts_quest_key=`。**日本語をシリアルで送るときは `$s.Encoding = UTF8` が必須**（PowerShell の既定は ASCII で、日本語が `?` になる）。

**話者の変更**: `>tts_quest_speaker=N`（既定 3）。ずんだもんの主な ID は 1 あまあま、3 ノーマル、7 ツンツン、22 ささやき、38 ヒソヒソ、75 ヘロヘロ、76 なみだめ。

**仕組みと注意**
- 返事を文ごとに分けて送り、できた順（`0.mp3`、`1.mp3`…）に再生する。続けて送ると 2 文目がサーバ側で遅れることがある。
- 429（リクエスト過多）のときは、サーバが返す `retryAfter` 秒だけ待って再送する。
- 合成が始まらないと、キーありで 25 秒、キーなしで 60 秒で諦め、画面のテキストのみになる。
- **クレジット表記が必要**: 音声を公開・配信するときは「VOICEVOX:ずんだもん」と表記する（VOICEVOX と TTS Quest の利用規約に従うこと）。

## サーボ・LED
Muse からは `stackchan.led`（`r`,`g`,`b`）と `stackchan.servo`（`x`,`y`,`ms`。x/y を省くと正面）で動かす。
シリアルからも試せる（`>` で始め、LF 付き1行で送る）:

| コマンド | 内容 |
|---|---|
| `>led=R,G,B` | 12 個の LED を同じ色に（`0,0,0` で消灯） |
| `>servo=X,Y[,MS]` | 首を動かす。X 60〜240（150 が正面）、Y 70〜90（90 が水平）。範囲外は丸める |
| `>servo=center` / `off` / `on` | 正面へ / トルクを切る / 入れる |
| `>anim=0` / `1` | 発話中の LED・首振りを止める / 戻す |
| `>sway=DEG,HALF_MS[,UP]` | 首振りの振れ幅、片道の時間、見上げる角度を変える（既定 15°, 700ms, 8°。再起動で戻る） |
| `>swaytest=SEC` | 話しかけずに、首振りを SEC 秒だけ動かす（調整用） |
| `>pet=0` / `1` | ナデナデの反応を止める / 戻す |
| `>dtap` / `>dtap=0` / `1` | 頭を 2 回タップしたことにする（なでなで発話の確認用）/ 2 回タップの判定を止める / 戻す |
| `>stroke=N` | 頭を N 回なでたことにする（ナデナデの段階の確認用） |
| `>ledfx=NAME[,SPEED[,R,G,B[,R2,G2,B2]]]` | LED の演出。rainbow / breath / blink / strobe / chase / wave / alternate / solid、`off` で止める |
| `>ledpreset=NAME` | party / ocean / christmas / rainbow / calm_breath / alert_red / warm_white / cool_blue |
| `>uifx=0` / `1` | 聞いている・考え中の LED を止める / 戻す |
| `>servo=off` → 手で正面に合わせる → `>servo=zero` → `>servo=on` | 正面（X 150, Y 90）の校正。NVS に保存。`>servo=zero_reset` で消す |
| `>servo=trim=DX,DY` | 正面を DX/DY 度だけずらして保存（Y はマイナスで上向き） |
| `>servo=pos` / `>touch` | デバッグ用。サーボの実位置とばねの状態 / 頭タッチの生の値 |
| `>motionlog` | 首の動きの履歴（直近 64 件。時刻・ソースの行番号・軸・角度）。RTC メモリにあり、ソフトウェア再起動では消えない |
| `>py32r=REG[,LEN]` / `>i2cr=ADDR,REG[,LEN]` | デバッグ用のレジスタ読み出し |

- 発話中は、音量に合わせて LED が光り、少し見上げて（8°）首が左右に揺れる。終わると元の色・位置に戻る
- LED は上の層から表示する: 発話（声に合わせてオレンジ）> ナデナデ（ピンク）> 聞いている（青の呼吸）・考え中（黄色の光が回る）> 演出 > 基本色。Muse からは `stackchan.led` の `effect` / `preset` で演出を指定できる
- 頭を前後になでると（タップは無視）、LED がピンクになり、見上げるか首をかしげ、画面のアバターが跳ねてハートが出る。LED の動きは 1.6 秒（`PET_FX_MS`）ごとに切り替わる: 喜びが 3 回分（`JOY_WAG` 2.5）に届くまでは wave と breath、それ以降は wave → breath → chase → blink の順。なで続けると喜びが増す: 3 回で首を小刻みに振る（4 回に 1 回は縦のうなずき）、6 回で首が 360° 回る（LED は虹色）。何もしないと 2 秒で 1 段冷める。手を離して 3 秒で元に戻る。発話中は反応しない
- Y は小さいほど見上げる（Y 70〜90 = 水平から最大 20° 上）
- サーボは公式 StackChan ファームと同じく、ESP32 側のばねモデルを 50Hz で計算し、20ms の移動として送る
- サーボの電源は PY32 のピン0（VM EN）、LED のデータ線は PY32 のピン13
- LED は CoreS3 から本体への 5V（AW9523 の BUS_EN・BOOST_EN）で光る。esp-bsp がこの2ビットを消すので、ドライバが 300ms ごとに立て直している

## Wi-Fi を PC から設定する
スマホから設定できないときは、USB シリアルから設定できる（パスワードは画面・チャットに残さない）:
```powershell
python -c "import serial,getpass,time; ss=input('ssid: '); pw=getpass.getpass('password: '); s=serial.Serial('COM7',115200); time.sleep(3); s.write(('>wifi='+ss+','+pw+'
').encode()); time.sleep(2); print(s.read(s.in_waiting).decode(errors='replace'))"
```
`@wifi ok <SSID> (restarting)` で保存され、そのネットワークが先頭になって再起動する。`>wifi_list` で保存済みの一覧（試す順）、`>wifi_forget=SSID` で削除。SSID は最初の `,` まで。
- 起動時、最後につないだネットワークは電波が -65 dBm 以上のときだけスキャンなしで再接続し、それより弱ければスキャンして電波の強い保存済みネットワークを選ぶ（SDK は -75。弱い家の Wi-Fi が強いテザリングより選ばれていた）

## 日本語の表示
`sdkconfig.stackchan` で `CONFIG_MUSE_CJK_FONT=y`（GNU Unifont、フラッシュ約 1.2 MB）。無効だと返事の日本語が □ になる。`tools/build.sh` は、`sdkconfig.stackchan` に書いた項目をビルドディレクトリの古い sdkconfig から消してから作るので、項目を足せばそのまま反映される。

## モンゴル語（キリル文字）
- 画面: `components/stackchan_fonts/stackchan_font_cyr_16.c`（GNU Unifont 8×16、U+0400〜U+052F、約 5 KB）を字幕フォントの CJK の後ろにつなぎ、キリル文字を含む文は CJK と同じ経路で描く（パッチ 0003 の `muse_ui.c` / `muse_text.c`）
- 音声: Google Cloud TTS にモンゴル語の声はない（`>tts_voices=mn-MN` は 0 件）ので、キリル文字の文はロシア語の声 `ru-RU-Wavenet-A` で読む（`>tts_voice_mn=` で変更。#13）
- 文ごとの言語判定: かな・漢字 = 日本語（`tts_voice`）、ラテン文字 = 英語（`tts_voice_en`、既定 `en-US-Neural2-C`）、キリル文字 = モンゴル語（`tts_voice_mn`）。`stackchan.say` の `voice` で 1 回だけ声を指定できる（パッチ 0005）
- シリアル: `>say=TEXT`、`>sayv=VOICE,TEXT`、`>tts_voices=LANG`（Google の声の一覧）

## トラブルシュート
### Wi-Fi に繋がらない
シリアルログ（115200 bps）の `link.wifi` を見る。ハートビートが `wifi=down` のままなら未接続。
- `disconnected reason=2`（AUTH_EXPIRE）が繰り返される ... 認証失敗。パスワード変更、AP 側が 5GHz 専用や WPA3 専用、接続台数の上限などを疑う。スマホのテザリングは 2.4GHz・WPA2 にする。RSSI が -70 dBm より良ければ電波は問題ない
- 保存済みネットワークは Muse アプリ（BLE セットアップ）から設定し直せる

### PC に COM ポートが出ない
データ線のないケーブル、または別の USB ポートで解決することが多い。それでもだめなら RST ボタン長押しでブートローダーに入れる。
- ポート違いに注意: CoreS3 は Espressif の USB-Serial/JTAG（VID 303A、ここでは COM7）。CP210x の COM（Core2 など別の機器）に書き込まない。ポートを確認してから `flash.ps1 -Port` を使う

### 書き込みが途中で切れる（USB-Serial/JTAG）
CoreS3 の USB は長い転送の途中で切れることがある（`flash.ps1` の一括書き込みが失敗する）。そのときは app（0x20000）を 512 KB ずつに分け、1 回ごとに esptool を起動して書く。
- 最後以外は `--after no_reset`、最後だけ `hard_reset`。切れたら同じ塊をやり直す（4 回まで試す）
- 全体を書いたら `verify_flash 0x20000 muse-gadget.bin` で照合する（`ota_data`（0x1d000）は起動後に書き換わるので、そこだけ不一致になっても正常）
- 書き込み先: bootloader 0x0、partition table 0x10000、ota_data 0x1d000、app 0x20000
- ビルド出力（`~/muse-gadget-sdk/esp32/build-muse-m5stack-cores3-stackchan/` の `muse-gadget.bin` など）を `build-out/` にコピーして使う

### ビルドが「イメージが大きすぎる」で失敗する
app は OTA スロット 4 MB（4,194,304 バイト）に収める必要がある。現在のイメージは約 4,132,864 バイトで余裕は 60 KB ほど。
- 機能を足して溢れたら、`sdkconfig.stackchan` の削減項目で戻す。すでに無効にしたもの: 使わない LVGL ウィジェット 12 種（ANIMIMG ほか）、LVGL のサンプル・デモ・ログ、`ASSERT_MALLOC` / `ASSERT_NULL` / `CHECK_ARG`、`COMPILER_OPTIMIZATION_ASSERTIONS_SILENT`、`ESP_ERR_TO_NAME_LOOKUP`
- セグメントが 64 KB 単位に揃うので、コードが少し増えただけで最大 64 KB 増えることがある
- 日本語フォント（Unifont、約 1.2 MB）が最大の項目。減らすなら対象文字を絞る

### ずんだもんがしゃべらない
- まず `>tts_engine=google` で Google に戻せる（Google のキーが入っていれば）
- シリアルログの `quest request … status` の行で、サーバの応答を見る。行が出なければリクエストが終わっていない（前の返事の待ちが長引いている）。`429` はリクエスト過多（待てば再送される）
- `quest: key valid (fast)` が出ればキーは有効、`NOT valid` なら登録し直す。ポイント切れは毎朝 9:00（日本時間）に戻る
- PC から見るなら、`https://api.tts.quest/v3/key/points?key=<キー>` でポイントを確認する
- 日本語をシリアルで試すときは UTF-8 で送る（上の「ずんだもんの声」の注意）

## 元のファームに戻す
HermesLLM に戻すときは、PlatformIO で `stackchan-arduino/examples/HermesLLM` を書き込む。

## Muse コマンド `stackchan.say`
Muse（エージェント）から任意のテキストをスタックチャンに喋らせる（`components/stackchan_tts/stackchan_say.c` + `patches/0004`）。
- 引数: `text`（文字列・必須）。1023 バイトを超える分は UTF-8 の文字境界で切り捨て
- 受け付けた時点で即座に `{"ok":true,"payload":{"queued":true,"bytes":N,"truncated":false}}` を返す（再生完了は待たない）
- 本体がアイドルになったら、選んである声（Google またはずんだもん）で合成して再生。`voice` の指定（`>sayv=`）は Google の声名なので、ずんだもんのときは無視される（話者は `>tts_quest_speaker=`）。返事と同じ経路なので、アバターの speaking 表示・字幕・発話中の LED と首振り（`stackchan_hw`）もそのまま連動する
- チャットには投稿しない（履歴に残らない）。再生前に新しい say が来たら置き換え。会話中などで 60 秒以内に始められなければ破棄
- 再生中に PWR を押すと中断して通常の録音に移る
- Google を選んでいて TTS キーが未設定なら `tts_not_configured` エラーを返す（ずんだもんはキーなしでも動く）

## なでなで発話（頭を 2 回タップ。#12）
頭を軽く 2 回タップすると、スタックチャンが Muse に「何か話して」と頼み、返ってきた話題を喋る。話題リスト・先読み・差し込み（ニュース・天気・日付・近くのトリビアやグルメなど、公開してよいもの）は**すべて Muse 側**。本体は合図を送って返事を喋るだけ。
- 判定（`stackchan_hw.c`）: 300ms 以内に離す軽いタップを、1 回目の押下から 500ms 以内にもう 1 回。間になでる動き（ストローク）が入る、長く触れる、なでている最中（ナデナデの喜びの間）、発話中は数えない。クールダウンなし。なでる反応（ナデナデ・うなずき・スピン）とは別
- 合図: 文頭に目印 `「なでなで」`（`STACKCHAN_TAP_MARKER`）を付けた次のテキストをチャットに送る。Muse はこの目印で発話用ターンと判別し、先読みしたネタから 1〜2 文・80 文字くらいの口語で返す
  > 「なでなで」頭を2回タップされたよ。先読みしてある話題から1つ選んで、そのまま声に出して話せる自然な口語で、1〜2文・80文字くらいで話して。
  - 目印や文面を変えるときは `stackchan_say.c`（`stackchan_tap_talk`）と Muse 側の指示を揃える。チャット履歴にはユーザーの発言として残る
- 返事: 普段の会話と同じ経路で、選んである声で喋り、字幕・アバター・LED・首振りも連動（`patches/0007`。`stackchan.say` と同じく音声タスクが空いたときに始まる。再生中に PWR を押すと中断）
- 喋る範囲: 返事に 「」 があれば、喋るのは 「」 の中身だけ（前置きなどの地の文は喋らない。複数あれば順につなぐ）。 「」 がない返事は全文を喋る。字幕には返事の全文を出す（`stackchan_quoted_speech`。なでなで発話の返事にだけ使い、普段の会話の返事は変えない）
- 二重発話の防止（発話経路は「返事の発話」の 1 本）:
  - 1 回の 2 回タップにつき、喋る返事メッセージは 1 つだけ。1 つ喋り始めたら、同じターンの他のメッセージは字幕だけで喋らない。「」 のない返事は、「」 のあるメッセージが続くかもしれないので 2 秒待ち、「」 のあるメッセージが同じターンにあれば、ないほう（地の文）は喋らない
  - なでなで発話のターンが終わったあと、遅れて届いた返事を「あとから届いた返事」として別に再生しない
  - 返事が喋られたターンでは、同じ間に Muse から来た `stackchan.say`（終了後 5 秒以内を含む）は捨てる。返事が喋られなかった（フォールバック）ときは、待たせていた say をそのまま再生する
  - 返事の途中（60 秒まで）の 2 回タップは受け付けない（`>dtap` も同じ）
- フォールバック: 送ってから 10 秒（`ASK_TIMEOUT_US`）返事が始まらなければ、本体の定型文を 1 つ喋る（`stackchan_fallback_phrase` の 6 パターンからランダム、同じものは続けない）。送信自体ができないときも、エラー表示のあとに定型文を喋る
- シリアルで試す: `>dtap`（2 回タップしたことにする）

## ライセンス
自作部分は Apache-2.0（`LICENSE`）。`patches/` は上流 muse-gadget-sdk（Apache-2.0）への差分で、上流の著作権表示はそのまま残る。m5stack-avatar (MIT) を参考/流用する場合は、ヘッダーとライセンス表記を残す。
Jollybot（SDK 同梱アバター）は Apache の対象外なので触らない。
