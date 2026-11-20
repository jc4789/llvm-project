// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

// nos-link の引数。長い名前は "--名前=値" の形だけを受ける。

include "llvm/Option/OptParser.td"

class Long<string name> : Joined<["--"], name # "=">;

def output : JoinedOrSeparate<["-"], "o">, MetaVarName<"<ファイル>">,
  HelpText<"出力のファイル">;

def kind : Long<"kind">, MetaVarName<"<種類>">,
  HelpText<"出力の種類：program、library、driver、kernel、object（部分リンク）、uefi（UEFI の PE32+）">;

def entry : Long<"entry">, MetaVarName<"<シンボル>">,
  HelpText<"エントリーポイントのシンボル（object の他は必須）">;

// clang はリンクの入力の引数 -e と -r をそのまま渡す。
def e : Separate<["-"], "e">, Alias<entry>, MetaVarName<"<シンボル>">,
  HelpText<"--entry=<シンボル> と同じ">;

def r : Flag<["-"], "r">, Alias<kind>, AliasArgs<["object"]>,
  HelpText<"--kind=object と同じ">;

def library_path : JoinedOrSeparate<["-"], "L">, MetaVarName<"<フォルダー>">,
  HelpText<"-l で探すフォルダーを足す">;

def library : JoinedOrSeparate<["-"], "l">, MetaVarName<"<名前>">,
  HelpText<"-L のフォルダーから lib<名前>.a を探して読む">;

def start_lib : Flag<["--"], "start-lib">,
  HelpText<"ここから --end-lib までのオブジェクトを、アーカイブのメンバーと同じく参照された時だけ読む">;

def end_lib : Flag<["--"], "end-lib">,
  HelpText<"--start-lib の範囲を終える">;

def undefined : JoinedOrSeparate<["-"], "u">, MetaVarName<"<シンボル>">,
  HelpText<"シンボルを参照する（アーカイブから読み、不要セクションの削除で残す）">;

def imports : Long<"imports">, MetaVarName<"<ファイル>">,
  HelpText<"ドライバーのインポートの候補の一覧（一行に「プロバイダー シンボル」）">;

def exports : Long<"exports">, MetaVarName<"<ファイル>">,
  HelpText<"カーネルとライブラリーのエクスポートの一覧（一行に「プロバイダー シンボル」）">;

def keep_global : Long<"keep-global">, MetaVarName<"<シンボル>">,
  HelpText<"部分リンクでグローバルのまま残すシンボル。--keep-global と --keep-global-list が無ければ全部残し、あれば挙げたものの他をローカルにする">;

def keep_global_list : Long<"keep-global-list">, MetaVarName<"<ファイル>">,
  HelpText<"--keep-global のシンボルの一覧のファイル（一行に一つ）">;

def kernel_range : Long<"kernel-range">,
  MetaVarName<"<段数>,<イメージの下限>,<イメージの上限>,<ダイレクトマップの下限>,<ダイレクトマップの上限>">,
  HelpText<"カーネルが動けるページテーブルの段数（4 か 5）と、その段数で使えるアドレスの範囲。段数ごとに一つ">;

def strip : Flag<["--"], "strip">,
  HelpText<"関数名と DWARF のテーブル（DETACHED）を書かない">;

def error_limit : Long<"error-limit">, MetaVarName<"<数>">,
  HelpText<"出すエラーの数の上限（0 は上限なし）">;

def help : Flag<["--"], "help">, HelpText<"この説明を出す">;

def version : Flag<["--"], "version">, HelpText<"版を出す">;

def v : Flag<["-"], "v">, HelpText<"版を出して続ける">;
