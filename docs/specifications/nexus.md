# Nexus の仮想ゲート

[回路](../../nexus/nexus.h)の各信号は1ビット。`nexus_nand` は2入力の否定論理積 (NOT AND, NAND) を求め、両入力と出力を `NexusGate` に残す。`nexus_xor` は同じ種類のゲートを4個つなぎ、排他的論理和 (Exclusive OR, XOR) を求める。

| a | b | g0（否定論理積） | g1 | g2 | g3（排他的論理和） |
|---|---|---|---|---|---|
| 0 | 0 | 1 | 1 | 1 | 0 |
| 0 | 1 | 1 | 1 | 0 | 1 |
| 1 | 0 | 1 | 0 | 1 | 1 |
| 1 | 1 | 0 | 1 | 1 | 0 |

`g0` は戻り値の `gates[0]` を指す。入力が `10` のとき、最初の出力1を2か所に渡す。

```text
(a,b) → g0(1,0)=1 ┬→ g1(a,1)=0 ┐
                  └→ g2(b,1)=1 ┴→ g3(0,1)=1
```

回路の出力は `gates[3].out`。配列の1要素を1ゲートと数える。配線の分岐や入力を変えて繰り返した回数は加えない。[この単位を選んだ理由](../decisions/nexus.md)

リポジトリのルートで[全入力のテスト](../../nexus/test_nexus.c)を実行する。

```sh
gcc -std=c17 nexus/test_nexus.c -o test_nexus && ./test_nexus
```

## Mens の加算器と Memoria のレジスタ

[8ビット回路](../../nexus/byte.h)の `bits[0]` が最下位。`mens_add(a, b)` は初段の繰り上がり入力を0とし、各段の `carry.out` を次の段へ渡す。`sum` は[命令仕様](mens.md)どおり下位8ビット。`bits[7].carry.out` は観測用で、レジスタには書かない。

```text
各桁の a, b → pair.g3 と下位からの繰り上がり → sum.g3（和）
             pair.g0 と sum.g0 → 否定論理積 → carry（上位へ）
```

2と3を足すと下位からの繰り上がり出力は `01000000` で、和は5。255と1では `11111111` となり、和は0に戻る。1段は4ゲートの排他的論理和が2組と繰り上がり用の1個。8段で72個になる。

`memoria_step(old, data, enable)` は前回の `value` を `old` に受け取る。起動時は0。各ビットで `set_n` が0なら1を、`reset_n` が0なら0を書く。書き込み禁止時は両方が1になり、前の値を保つ。

```text
前の値  入力  書き込み  次の値
     0     2     1        2
     2   255     0        2
     2     5     1        5
```

最後の行の最下位では `set_n=0, reset_n=1`。前の出力0から `first_not_q=1 → q=1 → not_q=0 → q=1` と帰還し、安定した入出力を残す。同じゲートを再評価しても個数は増えない。制御用2個と帰還用2個を8組使い、計32個になる。

[回帰テスト](../../nexus/test_byte.c)は加算の全入力と、前の値・入力・書き込み信号の全組み合わせを調べる。

```sh
gcc -std=c17 nexus/test_byte.c -o test_byte && ./test_byte
```

## Mens の命令回路

[回路](../../nexus/mens.h)の `Mens` をゼロ初期化し、命令列と長さを `memory` と `size` に設定する。初期値を入れた別の配列と長さを `work` と `work_size` に設定する。出力先は `output`、診断先は `errors` に指定する。`mens_step(&m, &s)` は[命令](mens.md)が完了したときだけ真を返す。`MensSignals` の記録先は必須で、未完了でも今回の信号に置き換わる。

```text
番地 → fetch → 行選択 → opcode → decode[1..9] → 書き込み・分岐・入出力の許可
             → operand ┬→ 加算器 ← レジスタ
                        ├→ 即値・和・入力から選択 → write で新旧を選択 → acc_front → acc
                        ├→ 分岐先と番地+2から選択 → 完了なら候補、未完了なら現在の番地を前段へ
                        └→ select[i] → 入力選択 → 前段 → work[i]
```

`LEGE` で `waiting` が立ったら `input` に値を置き、`input_ready` を立てて同じ番地を再実行する。値65なら `read` と `write` が立ち、`acc.value` が65になる。続く `SALTAZ` では `zero=0` なので `take=0`。値0を読むと両信号が1になる。

`gates[0]` から `count` 個に制御・選択・番地計算の入出力を評価順に残す。`mens_gates(&s)` はこれにクロック反転と命令取り込み許可の3個、`add` の72個と、`opcode`、`operand`、レジスタの前段 `acc_front` と後段 `acc`、番地の前段 `input_stage[i]` と後段 `address[i]`、作業バイトの前段と後段にそれぞれ32個ずつと、待機・未読・停止の各段の計6個のラッチに各4個を加える。作業領域は先頭256バイトまで。命令の行選択は別に数え、総数に含める。`MensPhase` はクロックの各区間（phase）の記録。`low` と `high` は同じ回路の観測値なので一度だけ数える。`address[0]` が下位8ビット。次のステップには後段の `high.output` を渡す。

`low.acc` は実行前の値を保ち、`low.acc_front` は `write` が1なら新しい値、0なら実行前の値を取り込む。立ち上がりで `high.acc_front` の値が `high.acc` に移る。従来の `MensSignals.acc` はこの後段の記録を写したもの。書き込みの有無は `write` で読む。

`clock_n.a` はクロック入力、`clock_n.out` はその反転。低い間は `fetch` が立てば `load.out` が命令の取り込みを許可する。前段の `front` が次の番地を取り込み、後段の `output` は元の番地を保つ。高い間は命令と前段を閉じ、後段に前段の値を渡す。`opcode` と `operand` は低い間の記録を残す。

配列参照の保護、作業領域の接続バイト数の設定、命令列の格納、外部からの入力値と未読の設定、文字への変換とファイル操作はC側で、数に含めない。

`opcode_address` は指定したバイト番地、`operand_address` はその最下位を1にした値。命令列が接続され、停止しておらず、偶数開始（`aligned`）で値の番地が長さ未満（`below_size`）なら `fetch` が1になる。`sequential` は分岐しない場合の次の番地。奇数開始や末尾の1バイトでは両ラッチの許可を落とし、実行状態を保つ。信号記録の `00 00` は命令を取り込まなかったことを示す（`fetch=0` の場合）。

`rows` は接続した完全な行数。`fetch=1` なら `row`（番地÷2）を選ぶ。`inverted[i]` は行番号の下から第 `i` 桁（0始まり）とその反転を記録する。`path[i]` を下から `levels` 段たどると、各段の候補 `left` と `right`、否定論理積 `left_n` と `right_n`、出力 `out` を読める。`used=0` の直結段を飛ばす。最終出力の上位8桁が `opcode`、下位8桁が `operand` に入る。1行なら選択なしで直接取り込む。

`gates[work_start]` から作業番地を0番地から16番地ずつに区切り、各組の先頭に[上位4桁の一致判定](../decisions/nexus.md#作業番地の上位4桁を共有する)を8個記録する。`decode[9]` から第4〜7ビットを順に調べる。その出力から各番地の第0〜3ビットを調べ、番地順に8個ずつ記録する。最後の組も接続した番地だけを記録し、未接続なら共通部分もない。

各番地の最後の2個は `select_n[i]` と `select[i]`。続いて[選択信号をまとめる回路](../decisions/nexus.md#作業番地の選択から完了を求める)を段ごとに番地順で記録する。`store` が1になるのは `SCRIBE` で接続した1バイトを選んだときだけ。未接続や範囲外ではどれも選ばず、番地を保つ。

`select[i]` とその反転 `select_n[i]` でレジスタと旧値を選ぶ。`gates` の末尾に番地順で各24個を記録する。低い間の前段は `work_front[i]`、後段は `work_low[i]`。高い間の前段は `work_high_front[i]`、後段は `work[i]`。書き込み先は後段の許可ではなく `select[i]` で読む。

`target_valid` はラッチの値を分岐先とみなしたとき、偶数でそこから2バイト読めることを示す。[分岐先の検査](../decisions/nexus.md#分岐先を検査する)は `SALTAZ` の条件が成立しなくても行う。不正なら `take` も次番地の選択信号（完了）も0になる。[番地計算の記録](../decisions/nexus.md#命令の2バイト目を読む)は読み出せない場合も残す。

[比較テスト](../../nexus/test_mens.c)では入力65、0の順で全9命令を通り、その後に命令番号と値の全組を試す。

```sh
gcc -std=c17 nexus/test_mens.c imago/imago.c -o test_mens && ./test_mens
```

`low` と `high` の `waiting`、`input_ready`、`halted` には、待機・未読・停止の[前段と後段](../decisions/nexus.md#待機未読停止を保持する)を記録する。`MensSignals.waiting`、`MensSignals.input_ready`、`MensSignals.halted` は後段の記録を写したもの。`test_mens` の `q` は待機、未読、停止（`halted`）の順。入力待ちでは `read=0 q=100`、取り込むと `read=1 q=000` になる。停止後は `fetch=0` で3ビットとも保持する。

`stop` 行は停止出力を読み出し判定に戻した部分試験。`low` と `high` は各区間の停止出力、直後の `fetch` はその出力で再評価した読み出し許可を示す。`stop next` は次の周期の結果。`halt_enable` は停止要求 `halt_request` を示す。

`lege` 行は同じ命令のまま未読の出力を戻した部分回路の記録。待機、未読の順に `candidate=10` でも、クロックが高い間は前段 `front=00`、後段 `high=00` を保つ。`lege next` は次の空の `LEGE` を実行した結果。

## Anima を起動する

[仮想フラッシュ](../../nexus/flash.h)の `MensFlash` は命令専用の配列 `cells` と長さ `size` 以外をゼロ初期化する。配列は電源断をまたいで保持し、元の命令列や作業領域と重ねない。

- `flash_power_on` は電源断からだけ給電できる。`FLASH_PROGRAM` では `flash_erase` が全ビットを1にする。初回消去後、`flash_program` は同じ長さの命令列を書き込む。0から1に戻すビットがあれば全体を拒否する。
- `flash_power_off` は接続中の作業領域をゼロで上書きし、`cpu` を初期化して命令を切り離す。`cells` と初回消去済みの印は残す。
- `FLASH_RUN` では初回消去済みの `cells` を `cpu.memory` に直結し、消去と書き込みを拒否する。作業領域と出力先をつなぎ、従来どおり偶数番地から16ビットを同時に読む。

[保持のモデル](../decisions/nexus.md#命令を仮想フラッシュに残す)は同じプロセス内の仮想電源断に限る。ゲート数には行選択と取り込みを含め、保持素子、消去、書き込み、電源操作は含めない。

[仮想回路版](../../nexus/anima.c)も [Imago 版](../../anima/main.c)も `NUCLEUS_BOOT TESTA_LOOP` を Interpres で変換する。新しく展開したリポジトリのルートで次を実行する。

```sh
set -e
gcc -std=c17 anima/main.c imago/imago.c interpres/interpres.c -o ref
gcc -std=c17 nexus/anima.c interpres/interpres.c -o gates
printf VX | ./ref >expected 2>boot
printf VX | ./gates >reply 2>trace
cmp expected reply
grep -v '^回路 ' trace | diff -u boot -
```

標準出力は `1?`。標準エラー出力の「回路」行は直後の命令または待機に対応する。`store=1` の4行で `work` は `11223344` から順に先頭の1バイトずつが0になる。`branch=1` は条件分岐命令の印で、分岐の成立は `take` で読む。

```text
番地10で待機 → V → 86+170 → 0 → zero=1 take=1 → 番地20 → 1 → 番地10で待機
             → X → 88+170 → 2 → zero=0 take=0 → 番地16 → ? → 番地10で待機
```

番地64ビット、作業4バイトでは命令13行の選択が580個、その他の制御・選択・番地計算が1,596個、加算器が72個、記憶が32個×28バイトと4個×6ビットで計3,168ゲート。命令を繰り返しても同じ回路を使う。各ゲートを仮に上側の並列2個と下側の直列2個で作ると、トランジスタは3,168×4＝12,672個相当になる。前節の除外分やクロックの発生器、配線の駆動回路は含まない。[作業バイトも2段で保持する](../decisions/nexus.md#作業バイトを立ち上がりで更新する)仮想回路の値で、実機全体の必要数や下限を示す値ではない。
