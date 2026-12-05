//===--- NocturneDependencies.cpp - Nocturne の依存の報告 -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/Basic/NocturneDependencies.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/FileOutputBuffer.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"
#include <cassert>
#include <cstdint>
#include <iterator>

extern "C" {
#include "common/store/names.h"
#include "common/store/fold_table.h"
}

using namespace clang;
using namespace clang::nocturne;

namespace {

/// 先頭の行（3.2 の形式の識別子）。
constexpr llvm::StringLiteral Header = "NDEP";

/// 行の種類の語。DependencyKind の値で引く。
constexpr llvm::StringLiteral KindWords[] = {"OUT", "IN", "DEP", "MOD", "MISS"};
static_assert(std::size(KindWords) ==
                  static_cast<size_t>(DependencyKind::Miss) + 1,
              "DependencyKind の値ごとに語が一つ要る");

/// ストアの名前の畳み込み。name_fold は表を読むだけである。
const struct fold StoreFold = {FOLD_UNICODE, FOLD_PAIRS,
                               const_cast<uint64_t (*)[2]>(fold_pairs)};

llvm::Error rejectPath(StringRef Path, const Twine &Why) {
  return llvm::createStringError("'" + Path + "' は" + Why);
}

/// \p Path を NDEP のパスにする："." と ".." を除き、区切りをホストの物にし、
/// ドライブ文字を大文字にする。名前は全部ストアの名前の規則に合うこと。
llvm::Expected<std::string> normalize(StringRef Path) {
  namespace path = llvm::sys::path;
  if (!path::is_absolute(Path))
    return rejectPath(Path, "完全パスでない");

  SmallString<256> P(Path);
  path::remove_dots(P, /*remove_dot_dot=*/true);
  path::make_preferred(P);
  StringRef Root = path::root_name(P);
  if (Root.size() == 2 && Root[1] == ':')
    P[0] = llvm::toUpper(P[0]);

  StringRef Relative = path::relative_path(P);
  for (auto Name = path::begin(Relative), End = path::end(Relative);
       Name != End; ++Name)
    if (name_check(Name->data(), Name->size()) < 0)
      return rejectPath(Path, "名前 '" + *Name +
                                  "' がストアの名前の規則に合わない");
  return std::string(P);
}

/// 正規化したパス \p P の畳み込み。同じファイルを指すパスは同じ畳み込みを持つ。
std::string foldPath(StringRef P) {
  // 一つの符号点は、何 byte でも、4 byte 以下の符号点に畳まれる。
  std::string Folded(P.size() * 4, '\0');
  int64_t Size = name_fold(&StoreFold, P.data(), P.size(),
                           reinterpret_cast<uint8_t *>(Folded.data()),
                           Folded.size());
  assert(Size >= 0 && "ストアの規則に合う名前は畳める");
  Folded.resize(static_cast<size_t>(Size));
  return Folded;
}

} // namespace

void DependencyReport::add(DependencyKind Kind, StringRef Path) {
  llvm::Expected<std::string> P = normalize(Path);
  if (!P) {
    Rejected.push_back(llvm::toString(P.takeError()));
    return;
  }
  std::string &Kept = Paths[Kind][foldPath(*P)];
  if (Kept.empty() || StringRef(*P) < StringRef(Kept))
    Kept = std::move(*P);
}

llvm::Error DependencyReport::addFile(StringRef Path) {
  llvm::ErrorOr<std::unique_ptr<llvm::MemoryBuffer>> Buffer =
      llvm::MemoryBuffer::getFile(Path, /*IsText=*/false,
                                  /*RequiresNullTerminator=*/false);
  if (!Buffer)
    return llvm::createFileError(Path, Buffer.getError());

  auto Malformed = [&](size_t Line, const Twine &Why) {
    return llvm::createFileError(Path, Line, llvm::createStringError(Why));
  };
  StringRef Text = (*Buffer)->getBuffer();
  if (!Text.consume_front(Header) || !Text.consume_front("\n"))
    return Malformed(1, "先頭の行が NDEP でない");

  for (size_t Line = 2; !Text.empty(); ++Line) {
    size_t End = Text.find('\n');
    if (End == StringRef::npos)
      return Malformed(Line, "行が LF で終わらない");
    auto [Word, RowPath] = Text.take_front(End).split(' ');
    Text = Text.drop_front(End + 1);

    const auto *Kind = llvm::find(KindWords, Word);
    if (Kind == std::end(KindWords))
      return Malformed(Line, "行の種類 '" + Word + "' は NDEP に無い");
    if (RowPath.empty())
      return Malformed(Line, "行にパスが無い");
    add(static_cast<DependencyKind>(Kind - std::begin(KindWords)), RowPath);
  }
  return llvm::Error::success();
}

llvm::Error DependencyReport::write(StringRef Path) const {
  if (!Rejected.empty())
    return llvm::createStringError(llvm::join(Rejected, "、"));

  std::string Text;
  llvm::raw_string_ostream OS(Text);
  OS << Header << '\n';
  for (const auto &[Kind, Folded] : Paths) {
    std::vector<StringRef> Sorted;
    Sorted.reserve(Folded.size());
    for (const auto &Entry : Folded)
      Sorted.push_back(Entry.second);
    llvm::sort(Sorted);
    for (StringRef P : Sorted)
      OS << KindWords[static_cast<size_t>(Kind)] << ' ' << P << '\n';
  }

  llvm::Expected<std::unique_ptr<llvm::FileOutputBuffer>> Out =
      llvm::FileOutputBuffer::create(Path, Text.size());
  if (!Out)
    return llvm::createFileError(Path, Out.takeError());
  llvm::copy(Text, (*Out)->getBufferStart());
  if (llvm::Error E = (*Out)->commit())
    return llvm::createFileError(Path, std::move(E));
  return llvm::Error::success();
}
