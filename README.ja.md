# mcx_pwm_demo_BWV772

*[English version here](README.md)*

**[mcx-arduino-core](https://github.com/teddokano/mcx-arduino-core) の
デモスケッチ．第一声部と第二声部を別々の PWM ピンで制御して，2声の
ポリフォニーを鳴らす．**

[デモビデオあります<br />
![demo](extras/youtube.png)](https://youtube.com/shorts/eucV-gJnHdA)


| 声部 | ピン | FlexPWM サブモジュール |
|---|---|---|
| 第一声部（右手） | `PWM0` | A153: sm2 chB (P3_11) / N947: sm2 chB (P2_3) |
| 第二声部（左手） | `PWM2` | A153: sm1 chB (P3_9) / N947: sm1 chB (P2_5) |

曲は J.S.バッハ「インヴェンション第1番 ハ長調 BWV 772」全22小節．
インヴェンションは独立した2声のために書かれた曲で，独立した2つの PWM
チャネルというこのハードウェアの姿にそのまま対応する．FRDM-MCXA153 と
FRDM-MCXN947 の両方で実機確認済み．

`tone()` は使わない．`tone()` は CTIMER 割り込みで GPIO をトグルする
方式なので，出せるのは「鳴っているか，いないか」の矩形波だけで，しかも
同時に1音しか扱えない．ここでは PWM ペリフェラルそのものに音を出させ，
**duty を音量として使う**．波形の生成中に CPU は一切関与しない．

- 音程 → `analogWriteFrequency(pin, 周波数)` で PWM 周期を 1/周波数 に
- 音量 → `analogWrite(pin, duty)`（duty 128 ≒ 50% = 矩形波 = 最大音量，0 = 無音）

再生は `millis()` 駆動の状態機械で，`delay()` を使わない．2声を同時に
進行させるには必須で，`loop()` には他の処理を入れる余裕が残る．

## 2声が別々の音程を出せる理由

FlexPWM の周期レジスタは**サブモジュール単位**で，チャネル A/B はこれを
共有する．したがって同じサブモジュールに載る2本は同じ周波数しか出せず，
独立した音程を持てるのはサブモジュールをまたいだときだけ．

| 論理ピン | 物理ピン (A153) | サブモジュール | ch | 周期 |
|---|---|---|---|---|
| `PWM0` / `PWM1` | P3_11 / P3_10 | sm2 | B / A | 共有 |
| `PWM2` / `PWM3` | P3_9 / P3_8 | sm1 | B / A | 共有 |
| `PWM4` / `PWM5` | P3_7 / P3_6 | sm0 | B / A | 共有 |

このスケッチは右手に `PWM0`（sm2），左手に `PWM2`（sm1）を使う．
`PWM4`（sm0）が空いているので，3声のシンフォニアも原理的には載る．

## ほかの多声デモとの違い

マイコンで多声を鳴らすデモは多い．ただし音を作っているのはほぼ CPU 側で，
方式は3つに大別できる．

| 方式 | 代表例 | 性格 |
|---|---|---|
| タイマ割り込みで GPIO をトグル | [bhagman/Tone](https://github.com/bhagman/Tone) | 声部数＝ハードウェアタイマ数．Uno で3声，Mega で6声．そのタイマは他に使えなくなる |
| 1本の割り込みで多数のピンを叩く | [Arduino Tone Polyphony](https://diyelectromusic.com/2021/02/05/arduino-tone-polyphony/) | Uno で12声まで出る．ただし高音ほど音程精度が落ち，ピン1本＝音1つ固定で，CPU 時間を食う |
| PWM を DAC にしてソフト合成 | Mozzi，[ESP32Synth](https://github.com/danilogcrf2-oss/ESP32Synth) | 波形もエンベロープも自由．出力は1ピンにミックスされ，CPU は合成を回し続ける |

このデモはどれとも違って，**PWM ペリフェラルの周期レジスタが音程そのもの**
になっている．

- **発音中の CPU 負荷はゼロ**．`loop()` は丸ごと空いていて，2ms ごとの
  エンベロープ更新以外に何もしていない
- **古典的な Arduino ではこの方式が取れない．**`analogWrite()` の周波数が
  490/980Hz に固定されていて変えられないため．`analogWriteFrequency()` に
  相当するものを持つコアで初めて選択肢になる
- 声部数の上限を決めるのはタイマ数ではなく**サブモジュール数**（このチップ
  では3声）
- 楽譜は MusicXML から生成する．既存の変換器
  （[musicxml_to_arduino](https://github.com/shvelo/musicxml_to_arduino)，
  [XQuery/MusicXML to Arduino](https://en.wikibooks.org/wiki/XQuery/MusicXML_to_Arduino) など）は
  `tone()` 向けの単旋律配列を吐くものが中心

なおこれは英語圏を中心に調べた範囲の話で，網羅的ではない．「世界初」を
主張するものではなく，「定番の形ではない」という程度の意味．

## 用意するもの

| | 数 | |
|---|---|---|
| FRDM-MCXA153 **または** FRDM-MCXN947 | 1 | どちらでも同じスケッチが動く |
| 圧電サウンダ | 2 | 声部ごとに1個．発振回路を内蔵しない「受動型」であること |
| 1kΩ 程度の抵抗 | (2) | サウンダ1個で両声部を鳴らす場合のみ |
| USB ケーブル | 1 | PC と MCU-Link を繋ぐ．書き込みと給電を兼ねる |

圧電サウンダは，**発振回路内蔵のブザー（自励式）ではだめ**．内蔵の発振器が
自分の周波数で鳴ってしまい，こちらが与える周波数を無視するため，音程が
出せない．端子に加えた波形をそのまま鳴らす受動型（外部駆動型）を使うこと．

サウンダ1個で両声部を鳴らす場合に抵抗が要る理由は次節．

部品によって得意な音域が違うので，鳴らしてみて気に入らなければ
オクターブ設定などで調整する（「[耳で合わせる](#耳で合わせる)」）．

## 配線

![wiring](extras/wiring.png)

圧電サウンダを2個，それぞれ PWM ピンと GND の間に入れるだけ．

| | ピン |
|---|---|
| 右手（上声部） | `PWM0` = P3_11 |
| 左手（下声部） | `PWM2` = P3_9 |

サウンダ1個で両声部を鳴らしたい場合，**2本のピンを直結してはいけない**
（プッシュプル出力同士の短絡になる）．各ピンから 1kΩ 程度の抵抗を通して
から1点にまとめる抵抗ミキサにすること．

FRDM-MCXN947 も論理ピン名は同じで，配線もそのまま使える（`PWM0`=P2_3，
`PWM2`=P2_5，こちらは FlexPWM1）．

## ビルドと書き込み

### Arduino IDE を使う場合

#### **mcx--arduino-core**がインストールされてなければ..

1. **基本設定 → 追加のボードマネージャの URL** に mcx-arduino-core の
   インデックスを追加する．

   ```
   https://raw.githubusercontent.com/teddokano/mcx-arduino-core/main/package_nxp_mcx_index.json
   ```

2. **ボードマネージャ**で `mcx` を検索し，mcx-arduino-core を
   インストールする．

#### **mcx--arduino-core**をインストールした．またはインストール済みであれば..

1. `mcx_pwm_demo_BWV772.ino` を開く（フォルダごと．`pitches.h` と
   `score_BWV772.h` が同じフォルダにある必要がある）．
2. **ツール → ボード**で，使うボードを選ぶ．
   - `FRDM-MCXA153 (mcx-arduino-core)`
   - `FRDM-MCXN947 (mcx-arduino-core)`
3. **ツール → ポート**で MCU-Link のポートを選び，**書き込み**．

スケッチ側はボードによる変更が要らない．ボードを選び直すだけで両方で動く．

### arduino-cli を使う場合

```bash
arduino-cli compile -b nxp:mcx:frdm_mcxa153 .    # FRDM-MCXA153
arduino-cli compile -b nxp:mcx:frdm_mcxn947 .    # FRDM-MCXN947
```

```bash
arduino-cli upload -b nxp:mcx:frdm_mcxa153 -p /dev/cu.usbmodem<...> .
```

### 使用量

フラッシュ/RAM は A153 で 41% / 20%，N947 で 2% / 1%．楽譜データは
`const` なので .rodata（フラッシュ）に置かれ，RAM を消費しない．

## 音楽データ

`score_BWV772.h` は MusicXML から生成したもので，手入力ではない．

**元の MusicXML はこのリポジトリには含めていない．**バッハの作品自体は
パブリックドメインだが，符号化された楽譜データは第三者の成果物なので，
再配布はせず入手先を示すにとどめる．

- **Tobis Notenarchiv** <https://tobis-notenarchiv.de/wp/en/bach-archive/instrumental-works/keyboard-works/inventions/>

`score_BWV772.h` は生成済みなので，**演奏するだけなら MusicXML は要らない**．
テンポを変える，小節を切り出す，別の曲にするといった場合にだけ必要になる．
その場合は上記から Invention No.1 (BWV 772) の MusicXML を入手し，
`extras/BWV_0772.xml` として置いてから再生成する:

```bash
python3 extras/musicxml2score.py extras/BWV_0772.xml --quarter-ms 600 > score_BWV772.h
```

| オプション | 既定 | 意味 |
|---|---|---|
| `--quarter-ms` | 600 | 四分音符の長さ(ms)．テンポ |
| `--bars 1-8` | 全部 | 小節を切り出す |
| `--legato-max-step` | 2 | この半音数までの音程差をスラーにする |
| `--pitches` | `pitches.h` | 音名マクロの定義元 |

変換器の仕事:

- 第1段 → voice1，第2段 → voice2．1つの PWM チャネルは1音しか持てない
  ので，各段を単音に潰す（上段は最高音，下段は最低音＝外声を残す）
- タイは1つの長い音符に統合，装飾音符（grace）は捨てる
- 空白は明示的な休符で埋め，両声部の合計時間を一致させる
- スラー判定: 隙間なく続き，音程が違い，`--legato-max-step` 以内．
  同音反復と跳躍は必ず切る（跳躍をスラーにするとサイレンになる）
- 声部ごとの推奨オクターブ移調を，**各音が実際に鳴っている時間で
  重み付けした幾何平均**から計算して出力する（単純な最低音基準だと，
  終止の1音の低音に引きずられて全体が金切り声になる）

現在のデータ: 477音，全22小節，両声部とも 52800ms ちょうどで一致．

## 圧電サウンダとオクターブ移調

圧電サウンダはスピーカーではなく共振体で，数kHz付近の狭い帯域でしか
大きく鳴らない．一方この曲は C2〜C6 の**4オクターブ**にわたる．単一の
移調では収まらない（低音が鳴る位置まで上げると高音が 8kHz を超える）．

そこで移調量を声部ごとに持たせてある．

```c
#define VOICE1_OCTAVES    1   // 右手
#define VOICE2_OCTAVES    1   // 左手
```

| 設定 | 実音 | 性格 |
|---|---|---|
| 両方 `1`（現在） | 右手 524–2094Hz / 左手 130–932Hz | 原譜のオクターブ関係を保つ．低い方に寄せた設定 |
| 両方 `2` | 右手 1048–4188Hz / 左手 260–1864Hz | 同じく原譜どおりの関係で，1オクターブ上 |
| 右 `2` / 左 `3` | 右手 1048–4188Hz / 左手 520–3728Hz | 左手を畳んで可聴に．声部交差が常時発生し，音程はオクターブずれる |
| 両方 `0` | 原譜どおり | スピーカーで鳴らすならこれ |

`musicxml2score.py` は声部ごとの推奨値（このデータでは右 +2，左 +3）を
生成ヘッダの先頭コメントに書き出す．

### 耳で合わせる

**圧電サウンダは部品ごとに共振周波数が違うので（2〜4kHz 付近のものが
多い），同じ設定でも聞こえ方がかなり変わる．**ある部品では張りのある音に
なる音域が，別の部品では引っ込んで聞こえたりする．上の推奨値はあくまで
出発点として，実際に鳴らしながら好みの位置を探すのがよい．

- `VOICE1_OCTAVES` / `VOICE2_OCTAVES` を ±1 して聴き比べる．まずここ
- 2声のバランスが悪ければ `VOICE1_PEAK` / `VOICE2_PEAK`
- 歯切れが気に入らなければ `GATE_GAP_MS`（大きいほどスタッカート寄り）

声部ごとに違うサウンダを使っているなら，声部ごとに違う移調量にした方が
まとまることもある．対位法としては音程がオクターブずれるが，そもそも
聞こえなければ意味がない．

## アーティキュレーション

```c
#define ARTICULATION_ENVELOPE  0
```

| 値 | 方式 | セグメント列 |
|---|---|---|
| `0`（既定） | ゲート．full duty を1回で on/off し，切る音符の前に `GATE_GAP_MS` の無音を置く | `{peak,0} {peak,hold} {0,0} {0,gap}` |
| `1` | エンベロープ．duty をランプさせる．ソフトアタック，スラー境界は無音でなく50%ほどのディップ，休符へはフェードアウト | `{peak,rise} {peak,hold} {dip,fall}` |

エンベロープ方式は柔らかいが，圧電では**音の出だしが濁る**:

- ランプ中はパルスが極端に細く，細いパルスはスペクトルが広い．共振体は
  それを音程ではなくノイズとして鳴らすので，頭に「ザッ」が付く
- スラーの音は前音のディップから始まるので，全ての音が小さな
  クレッシェンドで始まる．16分音符が続くと線がぼやける

どちらの方式でも，音符の占有時間は `音価` のままでテンポは変わらない．

## 調整できるもの

| マクロ | 既定 | 意味 |
|---|---|---|
| `VOICE1_PIN` / `VOICE2_PIN` | `PWM0` / `PWM2` | 出力ピン．別サブモジュールであること |
| `VOICE1_OCTAVES` / `VOICE2_OCTAVES` | `1` / `1` | 声部ごとのオクターブ移調 |
| `VOICE1_PEAK` / `VOICE2_PEAK` | `128` / `112` | 発音時の duty（音量） |
| `ARTICULATION_ENVELOPE` | `0` | ゲート / エンベロープ |
| `GATE_GAP_MS` | `25` | ゲート方式で切る音符の前に置く無音．大きいほどスタッカート寄り |

テンポは変換時に決まる（`--quarter-ms`）．

## ファイル

| ファイル | |
|---|---|
| `mcx_pwm_demo_BWV772.ino` | 再生エンジン（状態機械，エンベロープ，移調） |
| `score_BWV772.h` | 生成された楽譜データ．**手で編集しない** |
| `extras/musicxml2score.py` | MusicXML → `score_BWV772.h` の変換器 |
| `extras/BWV_0772.xml` | 楽譜の元データ．**リポジトリには含まない**（上記から入手して置く） |
| `pitches.h` | 音名 → 周波数マクロ（Arduino 標準サンプル由来） |
| `extras/wiring.png` / `extras/youtube.png` / `extras/js_bach.png` | この README の図版 |

`extras/` はビルドに関与しない置き場．楽譜の元データ，変換器，README の
図版が入っている．Arduino のライブラリ仕様で「IDE がビルド対象にしない
フォルダ」と決められている名前なので，スケッチと一緒に配布しても
コンパイルの邪魔にならない．ビルドに必要なのは `.ino`，`pitches.h`，
`score_BWV772.h` の3つだけ．

## 音について

- **不協和はバッハのもの**で，変換の誤りではない．弱拍16分の経過音として
  2度・7度・三全音が現れ，発音時間の約22%を占める．矩形波2声なので
  うなりとして聴こえる．
- 声部を畳んだ設定（VOICE1_OCTAVES < VOICE2_OCTAVES）では，下声部が上声部より高くなる時間が約23%になる．オクターブを動かす以上避けられない代償
- 32分音符が2つあり 75ms．ゲート方式では音価がギャップより短い場合，
  ギャップを捨てて音価を優先する

## クレジット

- 音楽: Johann Sebastian Bach, Invention No. 1 in C major, BWV 772（パブリックドメイン）
- 楽譜データの入手先: [Tobis Notenarchiv](https://tobis-notenarchiv.de/wp/en/bach-archive/instrumental-works/keyboard-works/inventions/)（MusicXML 自体は同梱していない）
- エンジンの出発点: Arduino 標準サンプル [toneMelody](https://docs.arduino.cc/built-in-examples/digital/toneMelody/) by Tom Igoe
- `pitches.h`: 同サンプル付属のもの（パブリックドメイン）
- `extras/js_bach.png`: ChatGPT で生成したイラスト．歴史的な肖像画のスキャンではない
- このスケッチは MIT ライセンス — [LICENSE](LICENSE) 参照
