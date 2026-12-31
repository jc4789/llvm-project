<!--
SPDX-FileCopyrightText: Nocturne contributors

SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
-->

# Nocturne の方言（C と C++）

clang は、GNU の方言（`clang`・`clang++`）と Microsoft の方言（`clang-cl`）に加えて、Nocturne の方言を持つ。Nocturne の方言は
ISO C23 と ISO C++23 に、この文書の拡張を足した物である。GNU・Microsoft・clang 自身の拡張は持たない。

| 起動の名前 | 方言 | 自分を表すマクロ |
|---|---|---|
| `clang`・`clang++` | GNU | `__clang__`、`__GNUC__` |
| `clang-cl` | Microsoft | `__clang__`、`_MSC_VER` |
| `tsuki`・`tsuki++` | Nocturne | `__tsuki__`、`__tsuki_major__`・`__tsuki_minor__`・`__tsuki_patchlevel__`・`__tsuki_version__` |

方言は cc1 の `-nocturne-dialect`（`LangOptions::Nocturne`）で、起動の形 `--driver-mode=nocturne`・`nocturne++` が渡す。

## 1. プログラムと実装

- **実装**は、コンパイラーの資源のフォルダー（`-resource-dir`）の中の見出しである：組み込みの見出しと、C++ の標準ライブラリーの
  見出し。それ以外のソースは全部**プログラム**である。マクロの展開で出た字句は、その字句が書かれた場所で決まる。
- 予約の形の名前（`__` か、`_` と大文字で始まる名前）のうち、ISO がプログラムに与えていない鍵語と builtin は、実装の名前である。
  プログラムが書くと誤りになり、誤りの文が ISO か方言の書き方を言う（表は `clang/Basic/ImplementationNames.def`）。
  builtin は、この方言に在る物だけを数える：ほかの言語（Microsoft、OpenCL、HLSL ほか）にだけ在る builtin の名前は、方言では
  何も指さない普通の識別子で、プログラムが自分の宣言に使える（呼べば、宣言の無い名前の誤りになる）。
- プログラムの中では、次の物は誤りである：`__attribute__`、`__declspec`、コンパイラーが知っている `nocturne` 以外の名前空間の
  属性（`[[gnu::…]]`・`[[clang::…]]`・`[[msvc::…]]`）、GNU の `asm` の形（修飾子、`:` の後ろのオペランド、宣言の名前）、
  `#pragma GCC`・`#pragma clang`、GNU の方言の診断の群（文の式、`?:` の省略、case の範囲 ほか）。
- プログラムは、ほかのコンパイラー・OS・C の標準ライブラリーを名乗るマクロ（`__GNUC__`、`_WIN32`、`__linux__` ほか）を定義しない。
- 実装のソース（コンパイラーのランタイム compiler-rt、C++ の標準ライブラリー libc++・libc++abi・libunwind）を組む翻訳単位は、
  `--implementation=yes`（cc1 の `-nocturne-implementation`）で、全部が実装の書いた物になる。プログラムと、Nocturne へ移す
  ソフトウェアには使わない。
- 方言の規則の誤りは、警告の制御（`--warning=`、`#pragma nocturne warning`）で変えられない。
- `nocturne_` で始まる識別子は、方言の物である。

## 2. 型

- `T [[nocturne::vector(N)]]`：N 個のレーンを持つベクター。`T` は整数か浮動小数の型、`N` は整数の定数式。演算子（四則、ビット、
  シフト、比べ、`?:`、添字）はレーンごとに働く。ベクターとスカラーの演算は、スカラーを全部のレーンに写す。
- `T [[nocturne::x86_gs]]`・`T [[nocturne::x86_fs]]`（x86）：その型の物は、GS（FS）のセグメントの base からの番地にある。
  `*(T [[nocturne::x86_gs]] *)p` の読みは `mov reg, gs:[p]` になる。
- 関数の型の `[[nocturne::uefi]]`：UEFI の仕様の呼び方（UEFI 2.11 の 2.3.4）。`uefi` の環境だけが受ける。
- 関数の型の `[[nocturne::nonblocking]]`：その関数は待たない。待つ・記憶を確保する・`nonblocking` でない関数を呼ぶ本体は、
  コンパイラーが検査して知らせる。
- `_Float128` と定数の接尾辞 `f128`・`F128`（C23 の附属書 H）。Nocturne の対象の `<stdint.h>` は `int128_t`・`uint128_t` を持つ。
- `_Atomic` の付かない物への `<stdatomic.h>` の操作（`atomic_load_explicit(&x, …)` ほか）を受ける。

## 3. 宣言の属性

| 属性 | 付く物 | 意味 |
|---|---|---|
| `[[nocturne::inline(always)]]` | 関数 | 直接の呼び出しを、最適化の段に依らず、全部呼ぶ側に展開する |
| `[[nocturne::inline(never)]]` | 関数 | どの呼ぶ側にも展開しない。`always` と一緒には付かない |
| `[[nocturne::packed]]` | 構造体・共用体・列挙の定義 | 構造体と共用体は、メンバーを詰める：どのメンバーも揃えは 1 で、型の揃えも 1。基の型を書いていない列挙は、基の型が、列挙子を全部持てる最小の整数の型になる |
| `[[nocturne::naked]]` | 関数の定義 | 入口と出口のコードを出さない。本体はオペランドの無い `asm` の文だけ |
| `[[nocturne::no_stack_guard]]` | 関数 | スタックの守りを入れない（守りの値がまだ無い時に走る関数と、検査の失敗が呼ぶ関数） |
| `[[nocturne::returns_twice]]` | 関数 | 呼び出しが二度以上戻りうる（`setjmp`） |
| `[[nocturne::cold]]` | 関数 | まれにしか走らない |
| `[[nocturne::optimize(none)]]` | 関数 | 最適化の段に依らず、書いたとおりに組む：自分のフレームを持ち、呼び出しは呼び出しのまま（末尾呼び出しにしない）、どの呼ぶ側にも展開しない。`inline(always)` と一緒には付かない |
| `[[nocturne::format("printf", 書式, 最初)]]` | 関数 | 引数「書式」（1 から数える）が ISO C の `printf`（`"scanf"` なら `scanf`）の書式で、整える引数は「最初」から。`va_list` で受ける関数は 0 |
| `[[nocturne::export]]`・`import("ライブラリー")`・`optional`・`gate`・`keep`・`path("条件")`・`assumes("機能,…")`・`table("表")` | 関数・変数 | NOS のイメージとの境（Nocturne の `docs/nos.md`） |
| `[[nocturne::nonnull]]`・`slice("数")`・`handle("型")` | 引数・関数・メンバー | 宣言の注釈。`nonnull` に空と分かる値を渡す所は誤り |

文の属性：`[[nocturne::tail]] return f(引数);` は、その呼び出しを必ず末尾呼び出しにする（呼ばれる側が呼ぶ側のフレームを置き換える）。
そうできない呼び出しは誤り。

プログラムが書ける属性は、ISO の属性とこの文書の `nocturne::` の属性だけで、それ以外の属性（ほかの名前空間の物、綴りを誤った物）は
誤り。無視はしない：無視すると、配置や呼び方を決める属性の綴りの誤りが、黙って消える。

## 4. `asm` の文

```c
asm("文", in(場所) 値, out(場所) 物, inout(場所) 物, clobber(レジスター, …));
```

- **文**はアセンブラーの文（x86 は Intel の構文）で、文字列の定数。`{0}`・`{1}` は書いた順のオペランド、`{名前}` は式がその
  名前の物であるオペランドを指す。波括弧そのものは `{{`・`}}` と書く。`$` と null 文字は書けない。
- **オペランド**：`in` は命令の前に読む値。`out` は命令が書く物（命令が入力を読む前に書いてよいので、どの入力ともレジスターを
  共有しない）。`inout` は命令の前に読み、命令が書く物で、同じ場所を使う。`out` と `inout` は、代入できる物（ビットフィールドと
  ベクターの要素を除く）。
- **場所**：`reg` はコンパイラーが選ぶ汎用レジスター（整数かポインター、ポインターの幅まで）。`vector` はコンパイラーが選ぶ
  ベクターのレジスター（浮動小数かベクター）。`immediate` は命令の中の定数（`in` だけ、整数の定数式）。`immediate | reg` は、
  値が命令に入る定数（x86-64 では符号付きの 32 bit に収まる定数）なら命令の中、そうでなければ汎用レジスター（`in` だけ。
  定数かどうかは、関数の展開と最適化の後で決まる）。`condition(名前)` は、命令の後にアーキテクチャーの条件が成り立つか
  （`out` だけ、物は `bool`。x86 の名前は Jcc・SETcc の条件：`z`・`nz`・`c`・`nc`・`s`・`o`・`a`・`b`・`l`・`g` ほか。文は
  指せない）。それ以外の名前はそのレジスター。レジスターは、オペランドの型の幅の部分が使われる（`in(ecx)` に 64 bit の値を置くと `rcx`）。
  一つのレジスターは、別名（`al`・`ax`・`eax`・`rax`）を含めて、一つの文に一度だけ書ける。
- **`clobber`** は、命令が壊すレジスター。
- コンパイラーが場所を選ぶオペランド（`reg`・`vector`・`immediate`）は、文が必ず指す。
- 文は、呼び出しと同じに扱う：消さず、並べ替えず、文の後で記憶を読み直す。x86 では flags が壊れる物として扱う。
  スタックのポインターは、文の前後で同じでなければならない。
- ファイルの段の `asm("文");` と、`[[nocturne::naked]]` の関数の中の `asm("文");` は、オペランドを取らない。

例：

```c
uint64_t read_msr(uint32_t index) {
    uint32_t low, high;
    asm("rdmsr", in(ecx) index, out(eax) low, out(edx) high);
    return (uint64_t)high << 32 | low;
}

bool leave(uint64_t offset, uint64_t count) {   /* 一つの命令の引き算と、結果が 0 か */
    bool zero;
    asm("sub qword ptr gs:[{offset}], {count}", in(immediate | reg) offset, in(immediate | reg) count,
        out(condition(z)) zero);
    return zero;
}
```

## 5. builtin の関数と鍵語

| 名前 | 型 | 意味 |
|---|---|---|
| `nocturne_trap()` | `[[noreturn]] void(void)` | その場で、アーキテクチャーの不正命令の例外で止まる |
| `nocturne_break()` | `void(void)` | デバッガーのための例外。続けて走れる |
| `nocturne_return_address()` | `void *(void)` | この関数が戻る番地 |
| `nocturne_frame_address()` | `void *(void)` | この関数のフレームの番地 |
| `nocturne_stack_allocate(n)` | `void *(size_t)` | この関数のスタックに `n` byte を取る。少なくとも `max_align_t` に揃え、関数が戻るまで使える |
| `nocturne_likely(c)`・`nocturne_unlikely(c)` | `bool(bool)` | `c` を返す。`c` は、たいてい真（偽）。文の属性 `[[likely]]`・`[[unlikely]]` は C++ の物で、C には無い |
| `nocturne_unpredictable(c)` | `bool(bool)` | `c` を返す。`c` で分かれる分岐は予測できない |
| `nocturne_store_nontemporal(p, v)` | — | `*p = v` を、キャッシュの行を読み込まずに書く |
| `nocturne_convert(v, T)` | 鍵語 | `v` がベクターなら、レーンごとに `T` のレーンの型へ変換する（レーンの数は同じ）。`v` が数なら、変換して全部のレーンに写す |
| `nocturne_vector_shuffle(a, b, i…)` | — | `a` と `b` をつないだレーンから、定数の番号 `i…` のレーンを並べたベクター。-1 は値の決まらないレーン |
| `nocturne_vector_<演算>(…)` | — | レーンごとの演算。オペランドは一つのベクターの型（か一つの数の型）で、結果も同じ型 |

`nocturne_vector_<演算>` の演算（表は `clang/Basic/NocturneVectorOps.def`）：`min`・`max`（片方だけ NaN の時はもう片方）、
`abs`（符号付きの整数か浮動小数）、`sqrt`・`floor`・`ceil`・`trunc`・`round_even`・`fma`（浮動小数）、`add_saturate`・
`subtract_saturate`・`count_ones`（整数）。

## 6. pragma

```c
#pragma nocturne warning(push)
#pragma nocturne warning("名前", off | warn | error)
#pragma nocturne warning(pop)
```

名前と動作は、コンパイラーの引数 `--warning=<名前>=<動作>` と同じ。`#pragma nocturne` のほかの名前は誤り。
ISO の `#pragma STDC …` と、`#pragma once` を持つ。コンパイラーが GNU と Microsoft の方言のために持つ、名前空間の無い pragma
（`pack`・`weak`・`push_macro`・`comment`・`optimize` ほか）は、プログラムの中では誤り（`pack` は `[[nocturne::packed]]`）。
コンパイラーが知らない pragma は、ISO の決まりのとおり無視する（警告 `unknown-pragmas`）。

起動の形 `tsuki`・`tsuki++` は、警告 `lifetime-safety-permissive` を既定でエラーにする。この警告は C++ の関数ごとに、寿命の終わった
オブジェクトを指すポインター、参照、ビューの使用（解放後の使用、二重の解放、スコープの外での使用）と、ローカル変数のアドレスを
戻り値、メンバー、グローバル変数に残すことを検出する。ほかの警告と同じ方法で制御できる。

## 6.1 ISO の技術仕様書

C は、ISO/IEC TS 25755 の defer の文（`_Defer 文`。`<stddefer.h>` の `defer`）を持つ：囲むブロックを出る時に、どの出方でも
その文を走らせる。

## 7. 実装の場所

| 物 | 場所 |
|---|---|
| 方言の旗と、自分を表すマクロ | `clang/Basic/LangOptions.def`、`clang/lib/Frontend/InitPreprocessor.cpp` |
| 起動の形 | `clang/lib/Driver/Driver.cpp`・`ToolChain.cpp`（名前の表）、`clang/lib/Driver/ToolChains/Nocturne.cpp` |
| 属性の定義と説明 | `clang/Basic/Attr.td`・`AttrDocs.td` の Nocturne の節 |
| 規則（属性、builtin、`asm`、`nocturne_convert`） | `clang/lib/Sema/SemaNocturne.cpp` |
| `asm` の文の節と構文 | `clang/AST/StmtNocturne.h`、`clang/lib/Parse/ParseStmtAsm.cpp` |
| コード生成 | `clang/lib/CodeGen/CGNocturneBuiltin.cpp`、`CGStmt.cpp` の `EmitNocturneAsmStmt` |
| builtin の定義と、ベクターの演算の表 | `clang/Basic/Builtins.td` の末尾、`clang/Basic/NocturneVectorOps.def` |
| pragma | `clang/lib/Lex/Pragma.cpp` |
| 実装の名前と、置き換えの表 | `clang/Basic/ImplementationNames.def`、`clang/lib/Lex/Preprocessor.cpp` |
