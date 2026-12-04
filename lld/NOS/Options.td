// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// nos-link の引数（docs/nos.md の 6 章）。全部 --名前=値 の形。

include "llvm/Option/OptParser.td"

def out : Joined<["--"], "out=">,
  MetaVarName<"<パス>">,
  HelpText<"出力のファイル">;

def kind : Joined<["--"], "kind=">,
  MetaVarName<"<種類>">,
  HelpText<"出力の種類：program、library、driver、kernel、object、uefi">;

def name : Joined<["--"], "name=">,
  MetaVarName<"<名前>">,
  HelpText<"イメージの名前（頭の name）">;

def entry : Joined<["--"], "entry=">,
  MetaVarName<"<名前>">,
  HelpText<"入口の名前">;

def attach : Joined<["--"], "attach=">,
  MetaVarName<"<名>=<パス>">,
  HelpText<"ファイルを添付のデータ（ATTACHED）に入れる。複数書ける">;

def debug_out : Joined<["--"], "debug-out=">,
  MetaVarName<"<パス>">,
  HelpText<"デバッグ情報（.NDBG）の出力のファイル">;

def version : Flag<["--"], "version">,
  HelpText<"版を表示して終わる">;

def help : Flag<["--"], "help">,
  HelpText<"引数の一覧を表示して終わる">;
