//===- Config.h -------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// nos-link の引数（docs/nos.md の 6 章）と、一回のリンクの全部の状態。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_CONFIG_H
#define LLD_NOS_CONFIG_H

#include "common/nos.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Support/MemoryBuffer.h"
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace lld::nos {

struct ObjectInput;
struct LibraryInput;
struct IRInput;
struct Partition;
struct Import;

/// 出力の種類。uefi のほかは、ファイルの種類（enum nos_kind）の値を持つ。
enum class OutputKind : uint64_t {
  Program = NOS_KIND_PROGRAM,
  Library = NOS_KIND_LIBRARY,
  Driver = NOS_KIND_DRIVER,
  Kernel = NOS_KIND_KERNEL,
  Object = NOS_KIND_OBJECT,
  Uefi = 0,
};

/// リンクの時の最適化の型（--lto=：docs/nos.md の 5.7）
enum class LTOMode { None, Thin, Full };

struct AttachSpec {
  std::string name;
  std::string path;
};

struct Config {
  std::string out;
  OutputKind kind = OutputKind::Program;
  std::string name;
  bool hasName = false;
  std::string entry;
  bool hasEntry = false;
  std::vector<AttachSpec> attach;
  /// --exports= のファイル。エクスポートの印を持つ名前のうち、どれをこのイメージのエクスポートにするかを、
  /// オブジェクトを組む時に決められない言語（Rust の rlib は、どのイメージに入るかを知らずに組まれる）の道具が渡す
  std::string exportsPath;
  bool hasExports = false;
  std::string debugOut;
  LTOMode lto = LTOMode::None;
  /// --optimize= の最適化の水準（0 から 3）
  unsigned optimizeLevel = 0;
  std::vector<std::string> inputs;
};

/// 添付のデータ（--attach と、オブジェクトの ATTACHED の塊）
struct Attached {
  std::string name;
  llvm::ArrayRef<uint8_t> data;
};

struct Ctx {
  Config arg;
  /// 入力の順
  std::vector<std::unique_ptr<ObjectInput>> objects;
  std::vector<std::unique_ptr<LibraryInput>> libraries;
  /// 中間表現の翻訳単位（入力の順）
  std::vector<std::unique_ptr<IRInput>> irInputs;
  /// アーキテクチャーの名前の byte の昇順（出力の ARCHITECTURES の並び）
  std::vector<std::unique_ptr<Partition>> partitions;
  /// インポートの相手。鍵は Import::id
  std::map<std::string, std::unique_ptr<Import>> imports;
  /// 読んだファイルの記憶（入力と --attach）
  std::vector<std::unique_ptr<llvm::MemoryBuffer>> buffers;
  /// --attach のデータ（引数の順）
  std::vector<Attached> attachedFiles;
  /// --exports= の一覧の名前
  llvm::StringSet<> exportNames;
  /// 翻訳単位の数（全部のオブジェクトの和）
  uint64_t units = 0;

  void reset();
};

extern Ctx ctx;

/// 出力の種類がイメージか（オブジェクトと uefi でない）
inline bool outputIsImageKind(OutputKind k) {
  return k != OutputKind::Object && k != OutputKind::Uefi;
}

} // namespace lld::nos

#endif
