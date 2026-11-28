//===- Relocations.cpp ----------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 命令の書き換えの形は x86-64 psABI（~/Nocturne-specs/abi/x86-64-psABI.pdf）
// の命令の符号化による：
//   SLOT32_LOAD：mov r64, [rip + x]（8b /r、ModRM の mod 00 rm 101）を
//     lea r64, [rip + x]（8d /r）にする。
//   TP_SLOT32：REX.W mov r64, [rip + x]（REX 8b）を REX.W mov r64, imm32
//     （REX c7 /0）に、REX.W add r64, [rip + x]（REX 03）を REX.W add r64,
//     imm32（REX 81 /0）にする。REX.R は REX.B に移す。ほかの形はスロット
//     （中身は S - TP）を指す。
//   TLS_DESCRIPTOR32：lea rax, [rip + x]（48 8d 05）を mov rax, imm32
//     （48 c7 c0）にする。
//   TLS_CALL：call [rax]（ff 10）を 2 byte の nop（66 90）にする。
//   SLOT32_BRANCH（docs/records/nos-20261127/sekkei.md の 2.11）：
//     call [rip + x]（ff 15）を addr32 call rel32（67 e8）に、jmp [rip + x]
//     （ff 25）を nop と jmp rel32（90 e9）にする。どちらも 6 byte のままで、
//     rel32 は disp32 と同じ位置にあり、次の命令の番地も変わらない。
//
//===----------------------------------------------------------------------===//

#include "Relocations.h"
#include "InputFiles.h"
#include "Symbols.h"
#include "Synthetic.h"
#include "Unwind.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/MapVector.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/Endian.h"

using namespace llvm;
using namespace llvm::support::endian;

namespace lld::nos {

static const char *kindName(uint32_t kind) {
  switch (kind) {
  case NOS_X86_64_ABS64:
    return "ABS64";
  case NOS_X86_64_ABS32:
    return "ABS32";
  case NOS_X86_64_ABS32S:
    return "ABS32S";
  case NOS_X86_64_PC32:
    return "PC32";
  case NOS_X86_64_PC64:
    return "PC64";
  case NOS_X86_64_BRANCH32:
    return "BRANCH32";
  case NOS_X86_64_SLOT32:
    return "SLOT32";
  case NOS_X86_64_SLOT32_LOAD:
    return "SLOT32_LOAD";
  case NOS_X86_64_TP32:
    return "TP32";
  case NOS_X86_64_TP_SLOT32:
    return "TP_SLOT32";
  case NOS_X86_64_TLS_DESCRIPTOR32:
    return "TLS_DESCRIPTOR32";
  case NOS_X86_64_TLS_CALL:
    return "TLS_CALL";
  case NOS_X86_64_TLS_OFFSET32:
    return "TLS_OFFSET32";
  case NOS_X86_64_TLS_OFFSET64:
    return "TLS_OFFSET64";
  case NOS_X86_64_SECTION32:
    return "SECTION32";
  case NOS_X86_64_SECTION64:
    return "SECTION64";
  case NOS_X86_64_SLOT32_BRANCH:
    return "SLOT32_BRANCH";
  }
  return "?";
}

static void relocError(const Section &sec, const Reloc &r, const Twine &why) {
  error(sec.where(r.offset) + "：" + kindName(r.kind) + "（" +
        r.sym->describe() + "）：" + why);
}

//===----------------------------------------------------------------------===//
// シンボルの値
//===----------------------------------------------------------------------===//

Target classify(const Ctx &ctx, const Symbol &s) {
  switch (s.kind) {
  case Symbol::Kind::Defined: {
    const Section *sec = s.section;
    if (sec->discarded || !sec->live)
      return Target::Removed;
    if (sec->isTls())
      return Target::Tls;
    return sec->isMapped() ? Target::Image : Target::Unmapped;
  }
  case Symbol::Kind::Absolute:
    return Target::Absolute;
  case Symbol::Kind::ArrayFirst:
  case Symbol::Kind::ArrayEnd:
  case Symbol::Kind::ImageBase:
    return Target::Image;
  case Symbol::Kind::TlsBase:
    return Target::Tls;
  case Symbol::Kind::Undefined:
  case Symbol::Kind::Lazy:
    if (s.import)
      return Target::Import;
    return s.strongReference ? Target::Missing : Target::WeakZero;
  }
  llvm_unreachable("シンボルの種類");
}

uint64_t imageAddress(const Symbol &s) {
  switch (s.kind) {
  case Symbol::Kind::Defined:
    if (s.section->merged)
      return s.section->merged->outputAddress(s.section, s.value);
    return s.section->address + s.value;
  case Symbol::Kind::ArrayFirst:
    return s.array->startAddress;
  case Symbol::Kind::ArrayEnd:
    return s.array->endAddress;
  case Symbol::Kind::ImageBase:
    return 0;
  case Symbol::Kind::Absolute:
  case Symbol::Kind::TlsBase:
  case Symbol::Kind::Undefined:
  case Symbol::Kind::Lazy:
    break;
  }
  llvm_unreachable("イメージの中のシンボルではない");
}

uint64_t targetAddress(const Symbol &s, int64_t addend) {
  if (s.kind == Symbol::Kind::Defined && s.section->merged &&
      s.type == NOS_SYMBOL_SECTION)
    return s.section->merged->outputAddress(s.section, s.value + addend);
  return imageAddress(s) + addend;
}

uint64_t tlsOffset(const Symbol &s) {
  if (s.kind == Symbol::Kind::TlsBase)
    return 0;
  return s.section->tlsOffset + s.value;
}

int64_t threadPointerOffset(const Ctx &ctx, const Symbol &s) {
  return int64_t(tlsOffset(s)) - int64_t(ctx.tlsSpan);
}

// SLOT32_BRANCH の命令が call [rip + x]（ff 15）か jmp [rip + x]（ff 25）か。
static bool slotBranchInstruction(const Section &sec, const Reloc &r) {
  const uint8_t *at = sec.data.data() + r.offset;
  return r.offset >= 2 && at[-2] == 0xff && (at[-1] == 0x15 || at[-1] == 0x25);
}

// SLOT32_BRANCH を直接の呼び出しに書き換えられるか：行き先がイメージの中で、
// disp32 が命令の終わり（A が -4）。
static bool slotBranchRewritable(const Ctx &ctx, const Reloc &r) {
  return r.addend == -4 && classify(ctx, *r.sym) == Target::Image;
}

// TP_SLOT32 の命令を即値の形に書き換えられるか：disp32 の前が REX.W（48〜4f）、
// 8b か 03、ModRM の mod 00 rm 101 で、disp32 が命令の終わり（A が -4）。REX2
// （d5 と中身の 1 byte）と EVEX（62 と中身の 3 byte）の中身の byte は REX.W と
// 同じ値を取りうるので、disp32 の 4 byte 前が d5 か 6 byte 前が 62 なら、前の
// 命令の byte かもしれなくても書き換えずにスロットを使う（スロットはどの形
// でも正しい）。
static bool tpSlotRewritable(const Section &sec, const Reloc &r) {
  if (r.addend != -4 || r.offset < 3)
    return false;
  const uint8_t *at = sec.data.data() + r.offset;
  if ((at[-3] & 0xf8) != 0x48 || (at[-2] != 0x8b && at[-2] != 0x03) ||
      (at[-1] & 0xc7) != 0x05)
    return false;
  return !(r.offset >= 4 && at[-4] == 0xd5) &&
         !(r.offset >= 6 && at[-6] == 0x62);
}

//===----------------------------------------------------------------------===//
// 走査
//===----------------------------------------------------------------------===//

namespace {
class Scanner {
public:
  explicit Scanner(Ctx &ctx) : ctx(ctx) {}
  void run();

private:
  void checkSection(const Section &sec);
  void scan(Section &sec, const Reloc &r);
  void scanTls(Section &sec, const Reloc &r);
  void scanUnwind();
  void baseRelocation(Section &sec, const Reloc &r);
  void dataImport(Section &sec, const Reloc &r);
  void reportUndefined();

  Ctx &ctx;
  MapVector<Symbol *, std::vector<std::string>> undefined;
};
} // namespace

// 出力の種類が持てない役割。
void Scanner::checkSection(const Section &sec) {
  bool process = ctx.runsInProcess();
  auto bad = [&](const Twine &why) { error(sec.where(0) + "：" + why); };
  switch (sec.role) {
  case NOS_ROLE_TLS_DATA:
  case NOS_ROLE_TLS_ZERO:
    if (!process)
      bad("ドライバー、カーネル、UEFI のイメージは TLS を持たない");
    break;
  case NOS_ROLE_INIT:
  case NOS_ROLE_FINI:
    if (!process)
      bad("ドライバー、カーネル、UEFI のイメージは init と fini を持たない");
    else if (sec.size % 8)
      bad("init と fini のセクションの大きさが 8 の倍数でない");
    break;
  case NOS_ROLE_BLOB:
    if (ctx.arg.kind == OutputKind::Uefi)
      bad("UEFI のイメージはツール用のデータを持たない");
    break;
  }
}

void Scanner::run() {
  ctx.slots = make<SlotsChunk>();
  if (ctx.canImport())
    ctx.thunks = make<ThunksChunk>(*ctx.slots);
  if (ctx.arg.kind == OutputKind::Library && ctx.tlsResolver)
    ctx.descriptors = make<DescriptorsChunk>(*ctx.tlsResolver);
  for (ObjectFile *f : ctx.objects) {
    for (Section *sec : f->sections) {
      if (!sec->live)
        continue;
      checkSection(*sec);
      if (sec->isMapped() || sec->role == NOS_ROLE_TLS_DATA)
        for (const Reloc &r : sec->relocs)
          scan(*sec, r);
    }
  }
  scanUnwind();
  // ディスクリプターの 1 語目は、中核のライブラリーの解決の関数のインポート
  // （中核のライブラリー自身なら、その定義）。
  if (ctx.descriptors && !ctx.descriptors->symbols.empty()) {
    Target t = classify(ctx, *ctx.tlsResolver);
    if (t != Target::Image && t != Target::Import)
      error(Twine("TLS のディスクリプターの解決の関数 ") + NOS_TLS_RESOLVER +
            " が、リンクの入力のイメージ（中核のライブラリー core.NLIB）にも"
            "ライブラリーの中にも無い");
  }
  reportUndefined();
}

void Scanner::scan(Section &sec, const Reloc &r) {
  Symbol &s = *r.sym;
  Target t = classify(ctx, s);
  auto bad = [&](const Twine &why) { relocError(sec, r, why); };
  switch (t) {
  case Target::Missing:
    if (undefined[&s].size() < 3)
      undefined[&s].push_back(sec.where(r.offset));
    return;
  case Target::Removed:
    return bad("捨てたか削除したセクションのシンボルを指す");
  case Target::Unmapped:
    return bad("マップしないセクションのシンボルを指す");
  case Target::Import:
    // TLS の解決の関数は自分のイメージの TLS ブロックだけを扱う（docs/nos.md の
    // 5.5）。
    if (s.type == NOS_SYMBOL_TLS)
      return bad("TLS のシンボルはインポートできない");
    break;
  case Target::Image:
  case Target::Tls:
  case Target::Absolute:
  case Target::WeakZero:
    break;
  }
  switch (r.kind) {
  case NOS_X86_64_ABS64:
    if (t == Target::Image)
      return baseRelocation(sec, r);
    if (t == Target::Import)
      return dataImport(sec, r);
    if (t == Target::Tls)
      return bad("TLS のシンボルのアドレスは書けない");
    return;
  case NOS_X86_64_ABS32:
  case NOS_X86_64_ABS32S:
    if (t != Target::Absolute && t != Target::WeakZero)
      bad("絶対シンボルだけを指せる（イメージはベース 0 でリンクし、マップする"
          "側がベースを足すので、イメージの中のアドレスは 32 bit で書けない）");
    return;
  case NOS_X86_64_PC32:
  case NOS_X86_64_PC64:
    if (t != Target::Image)
      bad("PC 相対で指せるのはイメージの中のシンボルだけ");
    return;
  case NOS_X86_64_BRANCH32:
    if (t == Target::Import) {
      ctx.slots->add(&s);
      ctx.thunks->add(&s);
    } else if (t != Target::Image && t != Target::WeakZero) {
      bad("call と jmp で指せるのはイメージの中の関数とインポートだけ");
    }
    return;
  case NOS_X86_64_SLOT32_LOAD:
    if (t == Target::Image)
      return; // lea にする
    [[fallthrough]];
  case NOS_X86_64_SLOT32:
    if (t == Target::Tls)
      return bad("TLS のシンボルのスロットは作れない");
    ctx.slots->add(&s);
    return;
  case NOS_X86_64_SLOT32_BRANCH:
    if (!slotBranchInstruction(sec, r))
      return bad("命令が call [rip + x] か jmp [rip + x] でない");
    if (t == Target::Tls)
      return bad("TLS のシンボルは呼べない");
    if (slotBranchRewritable(ctx, r))
      return; // 直接の呼び出しにする
    ctx.slots->add(&s);
    return;
  case NOS_X86_64_TP32:
  case NOS_X86_64_TP_SLOT32:
  case NOS_X86_64_TLS_DESCRIPTOR32:
  case NOS_X86_64_TLS_CALL:
  case NOS_X86_64_TLS_OFFSET32:
  case NOS_X86_64_TLS_OFFSET64:
    return scanTls(sec, r);
  case NOS_X86_64_SECTION32:
  case NOS_X86_64_SECTION64:
    return bad("DWARF の部分の間の参照だけに使える");
  }
}

void Scanner::scanTls(Section &sec, const Reloc &r) {
  auto bad = [&](const Twine &why) { relocError(sec, r, why); };
  if (classify(ctx, *r.sym) != Target::Tls)
    return bad("TLS のシンボルではない");
  OutputKind kind = ctx.arg.kind;
  if (!ctx.runsInProcess())
    return bad("ドライバー、カーネル、UEFI のイメージは TLS を持たない");
  switch (r.kind) {
  case NOS_X86_64_TP32:
  case NOS_X86_64_TP_SLOT32:
    if (kind != OutputKind::Program)
      return bad("ライブラリーの TLS はスレッドポインターからの固定オフセットに"
                 "ない（ディスクリプターで参照する。-fPIC で組む）");
    if (r.kind == NOS_X86_64_TP_SLOT32 && !tpSlotRewritable(sec, r))
      ctx.slots->add(r.sym);
    return;
  case NOS_X86_64_TLS_DESCRIPTOR32:
    if (r.addend != -4)
      return bad("addend が -4 でない（lea rax, [rip + x] の形だけ）");
    if (kind == OutputKind::Library)
      ctx.descriptors->add(r.sym);
    return;
  }
}

// CONSTANT のセクションは RELOCATED に置く。CODE は書けない。
void Scanner::baseRelocation(Section &sec, const Reloc &r) {
  switch (sec.role) {
  case NOS_ROLE_CODE:
    return relocError(sec, r,
                      "CODE はリロケーションを持たないので、イメージのアドレス"
                      "の絶対値を置けない（PIC か PIE で組む）");
  case NOS_ROLE_CONSTANT:
    sec.needsRelocated = true;
    return;
  case NOS_ROLE_TLS_DATA:
    ctx.tlsTemplateRelocated = true;
    return;
  }
}

// インポートの slot は RELOCATED か DATA の中（docs/nos.md の 5.4）：CONSTANT
// のセクションは RELOCATED に置き、DATA のセクションはそのまま。CODE には
// 置けない。
void Scanner::dataImport(Section &sec, const Reloc &r) {
  if (sec.role != NOS_ROLE_CONSTANT && sec.role != NOS_ROLE_DATA)
    return relocError(sec, r,
                      "インポートのアドレスは CONSTANT か DATA のセクションに"
                      "だけ書ける（インポートの slot は RELOCATED か DATA の"
                      "中）");
  if (sec.role == NOS_ROLE_CONSTANT)
    sec.needsRelocated = true;
  ctx.dataImports.push_back({&sec, r.offset, r.addend, r.sym});
}

// アンワインドの表の記録の中のリロケーション：表は CONSTANT なので、イメージの
// 中を PC 相対で指すものだけ。関数と LSDA は直に、CIE の personality は間接の
// 符号（DW_EH_PE_indirect）でスロットを指す（SLOT32。スロットは RELOCATED に
// あり、中身にはマップする側がベースを足す）。
void Scanner::scanUnwind() {
  if (!ctx.unwind)
    return;
  for (const UnwindChunk::Placed &p : ctx.unwind->placed) {
    const UnwindRecord &rec = p.u->records[p.record];
    Section &sec = *p.u->section;
    for (uint32_t i = rec.relocFirst; i < rec.relocFirst + rec.relocCount;
         i++) {
      const Reloc &r = sec.relocs[i];
      if (r.kind == NOS_X86_64_SLOT32) {
        scan(sec, r);
        continue;
      }
      if ((r.kind != NOS_X86_64_PC32 && r.kind != NOS_X86_64_PC64) ||
          classify(ctx, *r.sym) != Target::Image)
        relocError(sec, r,
                   "アンワインドの表は CONSTANT に置くので、イメージの中を PC "
                   "相対で指すリロケーション（スロットを指す SLOT32 を含む）"
                   "だけを持てる");
    }
  }
}

void Scanner::reportUndefined() {
  for (auto &[s, refs] : undefined) {
    std::string text = ("未定義のシンボル：" + s->name).str();
    for (const std::string &ref : refs)
      text += "\n>>> 参照元：" + ref;
    error(text);
  }
}

void scanRelocations(Ctx &ctx) {
  Scanner(ctx).run();
}

//===----------------------------------------------------------------------===//
// 当てる
//===----------------------------------------------------------------------===//

namespace {
// 一つのリロケーションを当てる。
struct Applier {
  ChunkWriter &w;
  const Section &sec;
  const Reloc &r;
  uint8_t *loc;
  uint64_t p;

  void run() const;
  void bad(const Twine &why) const { relocError(sec, r, why); }
  void signed32(int64_t v) const;
  void unsigned32(uint64_t v) const;
  void abs64() const;
  void slotLoad() const;
  void slotBranch() const;
  void tpSlot() const;
  void descriptor() const;
  void call() const;
  int64_t tpOffset() const { return threadPointerOffset(w.ctx, *r.sym); }
};
} // namespace

void Applier::signed32(int64_t v) const {
  if (v != int64_t(int32_t(v)))
    bad("値 " + Twine(v) + " が 32 bit の符号付きに収まらない");
  write32le(loc, uint32_t(v));
}

void Applier::unsigned32(uint64_t v) const {
  if (v > UINT32_MAX)
    bad("値 0x" + Twine::utohexstr(v) + " が 32 bit の符号なしに収まらない");
  write32le(loc, uint32_t(v));
}

void Applier::abs64() const {
  const Symbol &s = *r.sym;
  switch (classify(w.ctx, s)) {
  case Target::Image: {
    write64le(loc, targetAddress(s, r.addend));
    if ((p & 4095) > 4096 - 8)
      return bad("ベースリロケーションの 8 byte の値がページ境界をまたぐ");
    w.baseRelocations.push_back(p);
    return;
  }
  case Target::Absolute:
    write64le(loc, s.value + r.addend);
    return;
  case Target::WeakZero:
    write64le(loc, r.addend);
    return;
  case Target::Import:
    write64le(loc, 0); // マップする側が書く
    return;
  case Target::Tls:
  case Target::Unmapped:
  case Target::Removed:
  case Target::Missing:
    break;
  }
  llvm_unreachable("走査で拒否した ABS64");
}

// mov r64, [rip + x] を lea r64, [rip + x] にして、シンボルを直接指す。
void Applier::slotLoad() const {
  if (classify(w.ctx, *r.sym) != Target::Image) {
    signed32(w.ctx.slots->slotAddress(*r.sym) + r.addend - p);
    return;
  }
  if (r.offset < 2 || loc[-2] != 0x8b || (loc[-1] & 0xc7) != 0x05)
    return bad("命令が mov r64, [rip + x] でない");
  loc[-2] = 0x8d;
  signed32(targetAddress(*r.sym, r.addend) - p);
}

// call [rip + x] と jmp [rip + x] を、行き先がイメージの中なら直接の呼び出し
// にする（走査が命令の形を確かめた）。
void Applier::slotBranch() const {
  if (!slotBranchRewritable(w.ctx, r)) {
    signed32(w.ctx.slots->slotAddress(*r.sym) + r.addend - p);
    return;
  }
  bool isCall = loc[-1] == 0x15;
  loc[-2] = isCall ? 0x67 : 0x90;
  loc[-1] = isCall ? 0xe8 : 0xe9;
  signed32(imageAddress(*r.sym) + r.addend - p);
}

// REX.W mov/add r64, [rip + x] を、即値の S - TP の mov/add にする。ほかの
// 形は、中身が S - TP のスロットを指す。
void Applier::tpSlot() const {
  if (!tpSlotRewritable(sec, r)) {
    signed32(w.ctx.slots->slotAddress(*r.sym) + r.addend - p);
    return;
  }
  uint8_t rex = loc[-3];
  uint8_t reg = (loc[-1] >> 3) & 7;
  loc[-3] = (rex & ~0x04) | ((rex & 0x04) >> 2);
  loc[-2] = loc[-2] == 0x8b ? 0xc7 : 0x81;
  loc[-1] = 0xc0 | reg;
  signed32(tpOffset());
}

void Applier::descriptor() const {
  if (w.ctx.arg.kind == OutputKind::Library) {
    signed32(w.ctx.descriptors->descriptorAddress(*r.sym) + r.addend - p);
    return;
  }
  if (r.offset < 3 || loc[-3] != 0x48 || loc[-2] != 0x8d || loc[-1] != 0x05)
    return bad("命令が lea rax, [rip + x] でない");
  loc[-2] = 0xc7;
  loc[-1] = 0xc0;
  signed32(tpOffset());
}

void Applier::call() const {
  if (w.ctx.arg.kind == OutputKind::Library)
    return; // 印だけ
  if (loc[0] != 0xff || loc[1] != 0x10)
    return bad("命令が call [rax] でない");
  loc[0] = 0x66;
  loc[1] = 0x90;
}

void Applier::run() const {
  const Symbol &s = *r.sym;
  switch (r.kind) {
  case NOS_X86_64_ABS64:
    return abs64();
  case NOS_X86_64_ABS32:
    return unsigned32(s.value + r.addend);
  case NOS_X86_64_ABS32S:
    return signed32(int64_t(s.value) + r.addend);
  case NOS_X86_64_PC32:
    return signed32(targetAddress(s, r.addend) - p);
  case NOS_X86_64_PC64:
    write64le(loc, targetAddress(s, r.addend) - p);
    return;
  case NOS_X86_64_BRANCH32: {
    Target t = classify(w.ctx, s);
    uint64_t target = t == Target::Import     ? w.ctx.thunks->thunkAddress(s)
                      : t == Target::WeakZero ? 0
                                              : imageAddress(s);
    return signed32(target + r.addend - p);
  }
  case NOS_X86_64_SLOT32:
    return signed32(w.ctx.slots->slotAddress(s) + r.addend - p);
  case NOS_X86_64_SLOT32_LOAD:
    return slotLoad();
  case NOS_X86_64_SLOT32_BRANCH:
    return slotBranch();
  case NOS_X86_64_TP32:
    return signed32(tpOffset() + r.addend);
  case NOS_X86_64_TP_SLOT32:
    return tpSlot();
  case NOS_X86_64_TLS_DESCRIPTOR32:
    return descriptor();
  case NOS_X86_64_TLS_CALL:
    return call();
  case NOS_X86_64_TLS_OFFSET32:
    return signed32(int64_t(tlsOffset(s)) + r.addend);
  case NOS_X86_64_TLS_OFFSET64:
    write64le(loc, tlsOffset(s) + r.addend);
    return;
  case NOS_X86_64_SECTION32:
  case NOS_X86_64_SECTION64:
    break;
  }
  llvm_unreachable("走査で拒否したリロケーション");
}

void applyRelocation(ChunkWriter &w, const Section &sec, const Reloc &r,
                     uint8_t *loc, uint64_t p) {
  Applier{w, sec, r, loc, p}.run();
}

// DWARF の中の値。削除したセクションを指す値は 0（DWARF 4 の ranges と loc
// では、0 が並びの終わりと読まれないように 1）にする。
void applyDebugRelocation(ChunkWriter &w, const Section &sec, const Reloc &r,
                          uint8_t *loc) {
  const Symbol &s = *r.sym;
  Target t = classify(w.ctx, s);
  bool wide = r.kind == NOS_X86_64_ABS64 || r.kind == NOS_X86_64_SECTION64 ||
              r.kind == NOS_X86_64_TLS_OFFSET64;
  uint64_t value;
  if (t == Target::Removed) {
    value = sec.dwarfPart == NOS_DWARF_RANGES || sec.dwarfPart == NOS_DWARF_LOC;
  } else if (r.kind == NOS_X86_64_ABS64 && t == Target::Image) {
    value = targetAddress(s, r.addend);
  } else if (r.kind == NOS_X86_64_ABS64 &&
             (t == Target::Absolute || t == Target::WeakZero ||
              t == Target::Import)) {
    value = t == Target::Absolute ? s.value + r.addend : 0;
  } else if ((r.kind == NOS_X86_64_SECTION32 ||
              r.kind == NOS_X86_64_SECTION64) &&
             t == Target::Unmapped && s.section->role == NOS_ROLE_DEBUG) {
    value = s.section->address + s.value + r.addend;
  } else if ((r.kind == NOS_X86_64_TLS_OFFSET32 ||
              r.kind == NOS_X86_64_TLS_OFFSET64) &&
             t == Target::Tls) {
    value = tlsOffset(s) + r.addend;
  } else {
    return relocError(sec, r, "DWARF の中で使えないリロケーションか、指す先");
  }
  if (wide) {
    write64le(loc, value);
    return;
  }
  if (value > UINT32_MAX && t != Target::Removed)
    return relocError(sec, r, "値が 32 bit に収まらない");
  write32le(loc, uint32_t(value));
}

// 中身を写してリロケーションを当てる。ZERO の中身は 0（名前付きの配列で DATA
// と並んだ ZERO だけがファイルに書かれる）。
void Section::write(ChunkWriter &w, uint8_t *buf) const {
  if (!hasContent()) {
    std::memset(buf, 0, size);
    return;
  }
  std::memcpy(buf, data.data(), size);
  if (role == NOS_ROLE_DEBUG) {
    for (const Reloc &r : relocs)
      applyDebugRelocation(w, *this, r, buf + r.offset);
    return;
  }
  if (role == NOS_ROLE_BLOB)
    return;
  for (const Reloc &r : relocs)
    applyRelocation(w, *this, r, buf + r.offset, address + r.offset);
}

} // namespace lld::nos
