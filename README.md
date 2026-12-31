# Calculus | 石英から自作OSへ

石英から材料を作り、自作のCPUとメモリを載せた実機で自作OSを起動する。製造の実現性と費用は未確認。

最初の目標は [Imagoで最初のプログラムを動かす](https://github.com/tommykey0925/calculus/issues/17) こと。週3〜5時間、6週間を目安に、独自の命令で2と3を足して5を一度だけ表示し、停止する。

[最初のプログラムを紙の上で動かす](docs/specifications/mens.md)と、どの命令でレジスタの値が5になるかを追える。

[Calculus の美学](PHILOSOPHY.md) に、名前の付け方や設計で大切にすることを記した。

## Imago で「5」を表示する

Linux で git と `gcc` を使う。リポジトリのルートから、最新のコミットを新しいディレクトリに展開する。

```sh
d=$(mktemp -d) && git archive HEAD | tar -x -C "$d" && (
    cd "$d" && gcc -std=c17 imago/imago.c imago/demo.c -o demo &&
    ./demo 2>trace && printf '\n' && cat trace
)
```

[サンプル](imago/demo.c)が標準出力に書くのは `5` の1文字。上の手順では、シェルで改行してから実行記録を表示する。

```text
5
01 02: 番地0→2 レジスタ0→2
02 03: 番地2→4 レジスタ2→5
03 00: 番地4→6 レジスタ5→5 表示
04 00: 番地6→8 レジスタ5→5 停止
```

### 第6週の振り返り

第1週に紙で追った番地とレジスタの変化を、第3週から実行記録で追えるようになった。第5週には、未知の命令で止まった番地も確認できた。

- 続ける習慣：命令を増やす前に手計算の表を書き、同じ入力の実行記録と照合する。
- 次の課題：C の配列を手で書かずに済むよう、[アセンブラを作る](https://github.com/tommykey0925/calculus/issues/9)。

## Lingua で同じプログラムを書く

[9命令の対応表と入力例](docs/specifications/lingua.md)で、上の実行記録と1行ずつ照合できる。[命令名にラテン語を選んだ理由](docs/decisions/lingua.md)には、英語と日本語で書いた場合も記した。

Interpres でこの4行を機械語に変換し、手書きの8バイトと照合する。続けて変換結果を Imago で実行する。

```sh
gcc -std=c17 imago/imago.c interpres/interpres.c interpres/test_interpres.c -o test_interpres
./test_interpres
```

[加算式](docs/specifications/lingua.md#加算式から同じ4命令を作る)からも同じ4命令を作れる。次のテストは `2+3` や `255+1` を変換し、手書き版と生成版をそれぞれ Imago で実行して、機械語、出力、停止位置を比べる。

```sh
gcc -std=c17 imago/imago.c interpres/interpres.c interpres/test_compile.c -o test_compile
./test_compile
```

## Testa に版を尋ねる

[最初の Testa](docs/specifications/testa.md) は `V` に `1`、それ以外に `?` を返す。次のテストで分岐先と応答を確認できる。

```sh
gcc -std=c17 imago/imago.c interpres/interpres.c testa/test_testa.c -o test_testa
./test_testa
```

## Imago で Anima を起動する

新しいディレクトリで [Anima](anima/main.c) を起動し、改行なしで `V` と `X` を送る。

```sh
d=$(mktemp -d) && git archive HEAD | tar -x -C "$d" && (
    cd "$d" && gcc -std=c17 imago/imago.c interpres/interpres.c anima/main.c -o run-anima &&
    printf VX | ./run-anima 2>boot && printf '\n' && cat boot
)
```

最初の行の `1?` が応答。続く記録には、[Nucleus の初期化](docs/specifications/mens.md#anima-の起動)から、Testa が番地10で入力を待ち、1バイト返して同じ番地に戻るまでが残る。

## なぜラテン語なのか

古代ローマでは、小石を使って計算した。ラテン語の *calculus* は、その「小石」と「計算」の両方を意味する。

「石で計算する」から「石から計算機を作る」へ。石英から始めるこの試みに、二つの意味を持つ Calculus という名前を選んだ。

一台の計算機が形になる過程を名前でたどれるように、各分野もラテン語で統一した。石から身体（Corpus）を作り、精神（Mens）と記憶（Memoria）を与える。最後に自作OSを起動し、そこに魂（Anima）を宿す。

## 命名規則

各分野の名前にはラテン語の名詞を1語使う。表示名は先頭を大文字、識別子は小文字にする。NucleusとTestaはAnimaの構成要素。ImagoはMensの命令を実行する。

|名称|意味|担当|
|---|---|---|
|Silex|火打ち石|原材料・シリコン精製|
|Officina|工房|半導体製造設備|
|Scintilla|火花|トランジスタ|
|Nexus|結合|電子回路|
|Mens|精神|CPU|
|Memoria|記憶|メモリ|
|Corpus|身体|マザーボード・筐体|
|Sensus|感覚|入出力装置|
|Imago|写し|シミュレータ|
|Lingua|言語|プログラミング言語|
|Interpres|翻訳者|アセンブラ・コンパイラ|
|Anima|魂|OS|
|Nucleus|核|カーネル|
|Testa|殻|シェル|


作業の再開方法は [AGENTS.md](AGENTS.md) を参照。
