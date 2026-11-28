//===- Declarations.cpp ---------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Declarations.h"
#include "InputFiles.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"
#include <cstring>

using namespace llvm;
using namespace llvm::support::endian;

namespace lld::nos {

int Declarations::provideIndex(StringRef name) const {
  auto it = llvm::partition_point(
      provided, [&](const Provider &p) { return p.name < name; });
  return it != provided.end() && it->name == name ? int(it - provided.begin())
                                                  : -1;
}

bool Declarations::providesProcess() const {
  return llvm::any_of(provided, [](const Provider &p) {
    return p.flags & NOS_PROVIDER_PROCESS;
  });
}

namespace {
class Collector {
public:
  explicit Collector(const Ctx &ctx) : ctx(ctx) {}
  Declarations run();

private:
  // レコードの並び：bytes（詰めを含むレコードの長さ。8 の倍数）、頭の残り、
  // NUL 終端の名前。fn(レコードの先頭, 名前) を順に呼ぶ。
  template <class Fn>
  void forEachRecord(const Section &sec, uint32_t headBytes, Fn fn);
  void require(const Section &sec, const uint8_t *rec, StringRef name);
  void provide(const Section &sec, const uint8_t *rec, StringRef name);
  void driver(const Section &sec, const uint8_t *rec, StringRef name);
  void rules(const Section &sec);
  void kernel(const Section &sec);
  void checkProviders();
  void checkKind();

  const KernelDeclaration *findKernel(uint32_t levels) const {
    for (const KernelDeclaration &k : d.kernels)
      if (k.entry.levels == levels)
        return &k;
    return nullptr;
  }

  const Ctx &ctx;
  Declarations d;
  const Section *driverSection = nullptr;
  // nos.kernel のセクションを読んだ（レコードが誤りで d.kernels が空でも）。
  bool kernelSeen = false;
};
} // namespace

template <class Fn>
void Collector::forEachRecord(const Section &sec, uint32_t headBytes, Fn fn) {
  ArrayRef<uint8_t> data = sec.data;
  for (uint64_t at = 0; at < data.size();) {
    uint32_t bytes =
        data.size() - at >= 4 ? read32le(data.data() + at) : uint32_t(0);
    if (bytes < headBytes + 2 || bytes % 8 || bytes > data.size() - at) {
      error(sec.where(at) + "：宣言のレコードの長さが合わない");
      return;
    }
    StringRef rest = toStringRef(data.slice(at + headBytes, bytes - headBytes));
    size_t nul = rest.find('\0');
    if (nul == StringRef::npos || nul == 0) {
      error(sec.where(at) + "：宣言のレコードの名前が空か、NUL で終わらない");
      return;
    }
    fn(data.data() + at, rest.take_front(nul));
    at += bytes;
  }
}

// 同じ名前の要求は一つにまとめる：major が違えばエラー、minor は大きい方。
void Collector::require(const Section &sec, const uint8_t *rec,
                        StringRef name) {
  uint32_t major = read32le(rec + 4), minor = read32le(rec + 8);
  for (Provider &p : d.required) {
    if (p.name != name)
      continue;
    if (p.major != major)
      error(sec.where(0) + "：プロバイダー " + name + " の要求の major が " +
            Twine(p.major) + " と " + Twine(major) + " で違う");
    p.minor = std::max(p.minor, minor);
    return;
  }
  d.required.push_back({name, major, minor});
}

// 同じ名前の提供は、版と旗も同じなら一つにする。旗は名前の NUL の後ろの、
// レコードの先頭から 4 に揃えた位置にあり、レコードの長さがその後ろまで届かな
// ければ 0（nos.h の struct nos_provider_record）。
void Collector::provide(const Section &sec, const uint8_t *rec,
                        StringRef name) {
  uint32_t bytes = read32le(rec), major = read32le(rec + 4),
           minor = read32le(rec + 8);
  uint64_t flagsAt = alignTo(sizeof(nos_provider_record) + name.size() + 1, 4);
  uint32_t flags = flagsAt + 4 <= bytes ? read32le(rec + flagsAt) : 0;
  for (const Provider &p : d.provided) {
    if (p.name != name)
      continue;
    if (p.major != major || p.minor != minor || p.flags != flags)
      error(sec.where(0) + "：プロバイダー " + name +
            " の提供が二つあり、版か旗が違う（" + Twine(p.major) + "." +
            Twine(p.minor) + " 旗 0x" + Twine::utohexstr(p.flags) + " と " +
            Twine(major) + "." + Twine(minor) + " 旗 0x" +
            Twine::utohexstr(flags) + "）");
    return;
  }
  d.provided.push_back({name, major, minor, flags});
}

void Collector::driver(const Section &sec, const uint8_t *rec, StringRef name) {
  uint32_t flags = read32le(rec + 4);
  if (driverSection) {
    error(sec.where(0) + "：ドライバーの宣言（nos.driver）が二つある\n>>> " +
          driverSection->where(0));
    return;
  }
  driverSection = &sec;
  if (flags & ~NOS_DRIVER_BOOT & 0xFFFFu)
    error(sec.where(0) + "：ドライバーの旗に知らない bit がある（0x" +
          Twine::utohexstr(flags) + "）");
  d.driver = DriverDeclaration{flags, name};
}

// ルールの形（nos.h の RULES）：キーが NOS_RULE_START の数の項がルールを
// 始め、その value の数（1 以上）の項が続く。
void Collector::rules(const Section &sec) {
  ArrayRef<uint8_t> data = sec.data;
  if (data.size() % NOS_RULE_TERM_BYTES) {
    error(sec.where(0) + "：ルールの大きさが項（24 byte）の倍数でない");
    return;
  }
  uint64_t count = data.size() / NOS_RULE_TERM_BYTES;
  for (uint64_t i = 0; i < count;) {
    const uint8_t *t = data.data() + i * NOS_RULE_TERM_BYTES;
    uint64_t value = read64le(t + 8);
    if (read32le(t) != NOS_RULE_START || read32le(t + 4) != 0 || !value ||
        value > count - i - 1) {
      error(sec.where(i * NOS_RULE_TERM_BYTES) + "：ルールの始まりの項が壊れて"
                                                 "いる");
      return;
    }
    for (uint64_t k = 1; k <= value; k++) {
      const uint8_t *term = t + k * NOS_RULE_TERM_BYTES;
      if (read32le(term) == NOS_RULE_START ||
          read32le(term + 4) > NOS_RULE_TERM_DATA) {
        error(sec.where((i + k) * NOS_RULE_TERM_BYTES) + "：ルールの項が壊れて"
                                                         "いる");
        return;
      }
    }
    i += 1 + value;
  }
  d.rules.insert(d.rules.end(), data.begin(), data.end());
}

// levels 段のページテーブルの線形アドレスの上半分の始まり。線形アドレスは
// 4 段で 48 bit、5 段で 57 bit で、上の bit は最上位の bit の写し。
static uint64_t upperHalf(uint32_t levels) {
  return ~0ull << (12 + 9 * levels - 1);
}

// 名前を持たないレコード（struct nos_kernel_record）の並び。段数ごとに一つで、
// 二つの範囲は空でなく、その段数の上半分にあり、重ならない（docs/nos.md の
// 7 章）。旗の bit 0〜15 は知らなければ扱えない（nos.h の拡張の規則）が、今は
// 一つも定義が無い。boot_flags はカーネルが分かる引き渡しの旗で、そのまま
// KERNEL に写す。
void Collector::kernel(const Section &sec) {
  kernelSeen = true;
  ArrayRef<uint8_t> data = sec.data;
  for (uint64_t at = 0; at < data.size();) {
    uint32_t bytes =
        data.size() - at >= 4 ? read32le(data.data() + at) : uint32_t(0);
    if (bytes < sizeof(nos_kernel_record) || bytes % 8 ||
        bytes > data.size() - at) {
      error(sec.where(at) + "：カーネルの宣言のレコードの長さが合わない");
      return;
    }
    nos_kernel_record r;
    std::memcpy(&r, data.data() + at, sizeof r);
    if (r.levels != 4 && r.levels != 5)
      error(sec.where(at) + "：カーネルの宣言の段数 " + Twine(r.levels) +
            " は 4 か 5 でない");
    else if (r.flags & 0xFFFFu)
      error(sec.where(at) + "：カーネルの宣言の旗に知らない bit がある（0x" +
            Twine::utohexstr(r.flags) + "）");
    else if (r.image_low >= r.image_high || r.direct_low >= r.direct_high)
      error(sec.where(at) + "：カーネルの宣言の範囲 [下限, 上限) が空");
    else if (r.image_low < upperHalf(r.levels) ||
             r.direct_low < upperHalf(r.levels))
      error(sec.where(at) + "：カーネルの宣言の範囲が、" + Twine(r.levels) +
            " 段の線形アドレスの上半分にない");
    else if (r.image_low < r.direct_high && r.direct_low < r.image_high)
      error(sec.where(at) +
            "：カーネルの宣言のイメージとダイレクトマップの範囲が重なる");
    else if (const KernelDeclaration *k = findKernel(r.levels))
      error(sec.where(at) + "：" + Twine(r.levels) +
            " 段のカーネルの宣言が二つある\n>>> " +
            k->section->where(k->offset));
    else
      d.kernels.push_back({{r.levels, r.flags, r.image_low, r.image_high,
                            r.direct_low, r.direct_high, r.boot_flags, 0},
                           &sec,
                           at});
    at += bytes;
  }
}

// プロバイダーの旗（nos.h の NOS_PROVIDER_*）：知らない bit 0〜15 は扱えない。
// PROCESS は SINGLE も立て、どちらもライブラリーだけが持ち、PROCESS は
// イメージに一つまで。一つのイメージの PROVIDES は、全部 SINGLE か、全部
// SINGLE でないか。
void Collector::checkProviders() {
  unsigned single = 0, process = 0;
  for (const Provider &p : d.provided) {
    if (p.flags & 0xFFFFu & ~(NOS_PROVIDER_PROCESS | NOS_PROVIDER_SINGLE))
      error("プロバイダー " + p.name + " の旗に知らない bit がある（0x" +
            Twine::utohexstr(p.flags) + "）");
    if ((p.flags & NOS_PROVIDER_PROCESS) && !(p.flags & NOS_PROVIDER_SINGLE))
      error("プロバイダー " + p.name +
            " は NOS_PROVIDER_PROCESS を立てて NOS_PROVIDER_SINGLE を立てない");
    if ((p.flags & (NOS_PROVIDER_PROCESS | NOS_PROVIDER_SINGLE)) &&
        ctx.arg.kind != OutputKind::Library)
      error("プロバイダー " + p.name +
            " の NOS_PROVIDER_SINGLE と NOS_PROVIDER_PROCESS はライブラリーだけ"
            "が持つ");
    single += bool(p.flags & NOS_PROVIDER_SINGLE);
    process += bool(p.flags & NOS_PROVIDER_PROCESS);
  }
  if (single && single != d.provided.size())
    error("提供するプロバイダーに、SINGLE のものとそうでないものが混ざる（一つの"
          "イメージは全部 SINGLE か、全部 SINGLE でない）");
  if (process > 1)
    error("NOS_PROVIDER_PROCESS を提供するプロバイダーが二つ以上ある");
}

// 出力の種類が持てない宣言。
void Collector::checkKind() {
  OutputKind kind = ctx.arg.kind;
  bool any = !d.required.empty() || !d.provided.empty() || d.driver ||
             !d.rules.empty() || !d.kernels.empty();
  if (kind == OutputKind::Uefi && any)
    error("UEFI のイメージは宣言（nos.requires など）を持たない");
  if (kind == OutputKind::Driver && !d.driver)
    error("ドライバーの宣言（nos.driver）が無い");
  if (kind != OutputKind::Driver && kind != OutputKind::Uefi && d.driver)
    error(
        "ドライバーの宣言（nos.driver）はドライバーのイメージだけが持つ\n>>> " +
        driverSection->where(0));
  if (!d.rules.empty() && kind != OutputKind::Driver &&
      kind != OutputKind::Program && kind != OutputKind::Uefi)
    error("ルール（nos.rules）はドライバーとプログラムのイメージだけが持つ");
  if (kind == OutputKind::Kernel && !kernelSeen)
    error("カーネルの宣言（nos.kernel）が無い");
  if (kind != OutputKind::Kernel && kind != OutputKind::Uefi &&
      !d.kernels.empty())
    error("カーネルの宣言（nos.kernel）はカーネルのイメージだけが持つ\n>>> " +
          d.kernels.front().section->where(d.kernels.front().offset));
}

Declarations Collector::run() {
  for (ObjectFile *f : ctx.objects) {
    for (Section *sec : f->sections) {
      if (sec->role != NOS_ROLE_DECLARATION || !sec->live)
        continue;
      if (sec->name == NOS_SECTION_REQUIRES)
        forEachRecord(*sec, sizeof(nos_provider_record),
                      [&](const uint8_t *rec, StringRef name) {
                        require(*sec, rec, name);
                      });
      else if (sec->name == NOS_SECTION_PROVIDES)
        forEachRecord(*sec, sizeof(nos_provider_record),
                      [&](const uint8_t *rec, StringRef name) {
                        provide(*sec, rec, name);
                      });
      else if (sec->name == NOS_SECTION_DRIVER)
        forEachRecord(*sec, sizeof(nos_driver_record),
                      [&](const uint8_t *rec, StringRef name) {
                        driver(*sec, rec, name);
                      });
      else if (sec->name == NOS_SECTION_KERNEL)
        kernel(*sec);
      else
        rules(*sec);
    }
  }
  llvm::sort(d.kernels,
             [](const KernelDeclaration &a, const KernelDeclaration &b) {
               return a.entry.levels < b.entry.levels;
             });
  // REQUIRES と PROVIDES は名前の byte の昇順（docs/nos.md の 5.4）。
  llvm::sort(d.provided, [](const Provider &a, const Provider &b) {
    return a.name < b.name;
  });
  checkProviders();
  checkKind();
  return std::move(d);
}

Declarations collectDeclarations(const Ctx &ctx) {
  return Collector(ctx).run();
}

} // namespace lld::nos
