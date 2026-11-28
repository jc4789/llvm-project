//===- Layout.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Layout.h"
#include "InputFiles.h"
#include "Synthetic.h"
#include "Unwind.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/MathExtras.h"
#include <optional>

using namespace llvm;

namespace lld::nos {

// x86-64 の page_shift は 12。
static constexpr uint32_t pageShift = 12;

const OutputRegion *ImageLayout::regionAt(uint64_t address) const {
  auto it = llvm::partition_point(
      regions, [&](const OutputRegion &r) { return r.address <= address; });
  if (it == regions.begin())
    return nullptr;
  --it;
  return address - it->address < it->memoryBytes ? &*it : nullptr;
}

namespace {
// 塊を置く場所。DataFile は DATA のファイルの中、DataZero は 0 で埋める部分。
enum Place : unsigned {
  Code,
  Constant,
  Relocated,
  DataFile,
  DataZero,
  placeCount
};

class Layouter {
public:
  Layouter(Ctx &ctx, ImageLayout &out) : ctx(ctx), out(out) {}
  void run(uint64_t firstAddress);

private:
  std::optional<Place> placeOfArray(const NamedArray &a) const;
  void collectSections();
  void collectInitFini(std::vector<Section *> &list);
  void collectSynthetic();
  void collectTls();
  uint32_t shiftOf(const Chunk *c) const;
  void assign(uint64_t firstAddress);
  void region(uint32_t kind, std::initializer_list<Place> places,
              uint32_t floor, uint64_t &address, uint32_t &imageShift);
  void finishRanges();
  void placeUnmapped();

  Ctx &ctx;
  ImageLayout &out;
  std::vector<Chunk *> lists[placeCount];
  // 置く時のアラインメントの下限：TLS テンプレートの先頭は tls_align、init と
  // fini の先頭は 8。
  DenseMap<const Chunk *, uint32_t> minShift;
  std::vector<Section *> tlsData, tlsZero, init, fini;
};
} // namespace

static Place placeOf(const Section &sec) {
  switch (sec.role) {
  case NOS_ROLE_CODE:
    return Code;
  case NOS_ROLE_CONSTANT:
    return sec.needsRelocated ? Relocated : Constant;
  case NOS_ROLE_DATA:
    return DataFile;
  case NOS_ROLE_ZERO:
    return DataZero;
  }
  llvm_unreachable("名前付きの配列になる役割だけ");
}

// 配列は一つのリージョンに続けて置く。DATA と ZERO が混ざれば、ZERO の分も
// ファイルに 0 を書く。CONSTANT の一つでも RELOCATED に置くなら全部を置く。
std::optional<Place> Layouter::placeOfArray(const NamedArray &a) const {
  bool code = false, constant = false, relocated = false, data = false,
       zero = false;
  for (const Section *m : a.sections) {
    if (!m->live)
      continue;
    code |= m->role == NOS_ROLE_CODE;
    constant |= m->role == NOS_ROLE_CONSTANT;
    relocated |= m->needsRelocated;
    data |= m->role == NOS_ROLE_DATA;
    zero |= m->role == NOS_ROLE_ZERO;
  }
  if (int(code) + int(constant) + int(data || zero) > 1) {
    error("名前付きの配列 " + a.name +
          " のセクションの役割が揃わない（CODE、CONSTANT、DATA と ZERO のどれか"
          "一つ）");
    return std::nullopt;
  }
  if (code)
    return Code;
  if (constant)
    return relocated ? Relocated : Constant;
  return data ? DataFile : DataZero;
}

void Layouter::collectSections() {
  DenseSet<const NamedArray *> seen;
  for (ObjectFile *f : ctx.objects) {
    for (Section *sec : f->sections) {
      if (!sec->live || sec->merged)
        continue;
      switch (sec->role) {
      case NOS_ROLE_CODE:
      case NOS_ROLE_CONSTANT:
      case NOS_ROLE_DATA:
      case NOS_ROLE_ZERO:
        if (NamedArray *a = sec->array) {
          if (!seen.insert(a).second)
            break;
          std::optional<Place> p = placeOfArray(*a);
          if (!p)
            break;
          for (Section *m : a->sections)
            if (m->live)
              lists[*p].push_back(m);
          break;
        }
        lists[placeOf(*sec)].push_back(sec);
        break;
      case NOS_ROLE_TLS_DATA:
        tlsData.push_back(sec);
        break;
      case NOS_ROLE_TLS_ZERO:
        tlsZero.push_back(sec);
        break;
      case NOS_ROLE_INIT:
        init.push_back(sec);
        break;
      case NOS_ROLE_FINI:
        fini.push_back(sec);
        break;
      case NOS_ROLE_UNWIND:
      case NOS_ROLE_DEBUG:
      case NOS_ROLE_DECLARATION:
      case NOS_ROLE_BLOB:
      case NOS_ROLE_STACK_SIZES:
        break;
      }
    }
  }
}

// priority の昇順、同じなら入力の順。間に詰め物が入らないように、要素の
// アラインメントは 8 以下。
void Layouter::collectInitFini(std::vector<Section *> &list) {
  llvm::stable_sort(list, [](const Section *a, const Section *b) {
    return a->priority < b->priority;
  });
  for (const Section *sec : list)
    if (sec->alignShift > 3)
      error(sec->where(0) + "：init と fini のセクションのアラインメントが 8 を"
                            "超える");
  if (!list.empty())
    minShift[list.front()] = 3;
  llvm::append_range(lists[Relocated], list);
}

void Layouter::collectSynthetic() {
  llvm::append_range(lists[Constant], ctx.merged);
  if (ctx.unwind) {
    lists[Constant].push_back(ctx.unwind);
    lists[Constant].push_back(ctx.unwindIndex);
  }
  if (ctx.thunks && !ctx.thunks->symbols.empty())
    lists[Code].push_back(ctx.thunks);
  if (ctx.slots && !ctx.slots->symbols.empty())
    lists[Relocated].push_back(ctx.slots);
  if (ctx.descriptors && !ctx.descriptors->symbols.empty())
    lists[Relocated].push_back(ctx.descriptors);
}

// TLS テンプレートは TLS ブロックと同じ並びで、先頭を tls_align に揃える。
void Layouter::collectTls() {
  uint32_t shift = 0;
  for (const Section *sec : tlsData)
    shift = std::max(shift, sec->alignShift);
  for (const Section *sec : tlsZero)
    shift = std::max(shift, sec->alignShift);
  out.tlsAlign = uint64_t(1) << shift;
  if (tlsData.empty())
    return;
  minShift[tlsData.front()] = shift;
  llvm::append_range(lists[ctx.tlsTemplateRelocated ? Relocated : Constant],
                     tlsData);
}

uint32_t Layouter::shiftOf(const Chunk *c) const {
  auto it = minShift.find(c);
  return it == minShift.end() ? c->alignShift
                              : std::max(c->alignShift, it->second);
}

// 一つのリージョン。中の塊の最大のアラインメント（1 << floor 以上）に揃え、
// 塊を順に置く。大きさが 0 ならリージョンを作らない（塊のアドレスはその位置）。
void Layouter::region(uint32_t kind, std::initializer_list<Place> places,
                      uint32_t floor, uint64_t &address, uint32_t &imageShift) {
  uint32_t shift = floor;
  for (Place p : places)
    for (const Chunk *c : lists[p])
      shift = std::max(shift, shiftOf(c));
  uint64_t base = alignTo(address, uint64_t(1) << shift);
  uint64_t offset = 0, fileEnd = 0;
  OutputRegion r;
  r.kind = kind;
  for (Place p : places) {
    for (Chunk *c : lists[p]) {
      offset = alignTo(offset, uint64_t(1) << shiftOf(c));
      c->address = base + offset;
      offset += c->size;
      r.chunks.push_back(c);
    }
    if (p != DataZero)
      fileEnd = offset;
  }
  if (!offset)
    return;
  r.address = base;
  r.memoryBytes = offset;
  r.fileBytes = fileEnd;
  out.regions.push_back(std::move(r));
  imageShift = std::max(imageShift, shift);
  address = base + offset;
}

// .NOS のイメージのリージョンは、それぞれの中の塊のアラインメント（ページ
// 以上）に揃える（間の隙間はマップしない）。UEFI の PE32+ のセクションは、
// アドレスの昇順で隣り合い、どれも SectionAlignment の倍数（PE の仕様の
// Section Table）なので、全部のリージョンを一番大きいアラインメントに揃え、
// それが SectionAlignment になる（Uefi.cpp）。
void Layouter::assign(uint64_t firstAddress) {
  uint32_t floor = pageShift;
  if (ctx.arg.kind == OutputKind::Uefi)
    for (const std::vector<Chunk *> &list : lists)
      for (const Chunk *c : list)
        floor = std::max(floor, shiftOf(c));
  uint64_t address = alignTo(firstAddress, uint64_t(1) << floor);
  uint32_t imageShift = floor;
  region(NOS_REGION_CODE, {Code}, floor, address, imageShift);
  region(NOS_REGION_CONSTANT, {Constant}, floor, address, imageShift);
  region(NOS_REGION_RELOCATED, {Relocated}, floor, address, imageShift);
  region(NOS_REGION_DATA, {DataFile, DataZero}, floor, address, imageShift);
  out.span = alignTo(address, uint64_t(1) << pageShift);
  out.align = uint64_t(1) << imageShift;
}

static nos_range rangeOf(const std::vector<Section *> &list) {
  if (list.empty())
    return {};
  uint64_t start = list.front()->address;
  return {start, list.back()->address + list.back()->size - start};
}

void Layouter::finishRanges() {
  out.init = rangeOf(init);
  out.fini = rangeOf(fini);
  out.tls = rangeOf(tlsData);
  for (Section *sec : tlsData)
    sec->tlsOffset = sec->address - out.tls.address;
  uint64_t offset = out.tls.bytes;
  for (Section *sec : tlsZero) {
    offset = alignTo(offset, uint64_t(1) << sec->alignShift);
    sec->tlsOffset = offset;
    offset += sec->size;
  }
  out.tlsBytes = offset;
  if (!offset) { // TLS が無い：nos.h では tls と tls_align も 0
    out.tls = {};
    out.tlsAlign = 0;
  }
  ctx.tlsSpan = offset ? alignTo(offset, out.tlsAlign) : 0;
  // 名前付きの配列の範囲。collectSections が置かなかった配列（残ったセクションが
  // 無いか、全部 MERGE でまとめた）は長さ 0 で、先頭も終わりもイメージのベース
  // （どの役割のリージョンにも決まらないので、役割に依らずイメージの中にある
  // アドレスにする）。
  for (auto &[key, a] : ctx.arrays) {
    if (llvm::none_of(a->sections, [](const Section *m) {
          return m->live && !m->merged;
        })) {
      a->startAddress = a->endAddress = 0;
      continue;
    }
    auto live = [](const Section *m) { return m->live; };
    auto first = llvm::find_if(a->sections, live);
    auto last = llvm::find_if(llvm::reverse(a->sections), live);
    a->startAddress = (*first)->address;
    a->endAddress = (*last)->address + (*last)->size;
  }
}

// マップしないもの：DWARF の部分の中の位置と、BLOB_DATA の中の位置。UEFI の
// PE32+ と --strip は DWARF を書かない。
void Layouter::placeUnmapped() {
  bool dwarf = !ctx.arg.strip && ctx.arg.kind != OutputKind::Uefi;
  for (ObjectFile *f : ctx.objects) {
    for (Section *sec : f->sections) {
      if (!sec->live)
        continue;
      uint64_t *end;
      if (sec->role == NOS_ROLE_DEBUG && dwarf) {
        end = &out.dwarfBytes[sec->dwarfPart];
        out.dwarf[sec->dwarfPart].push_back(sec);
      } else if (sec->role == NOS_ROLE_BLOB) {
        end = &out.blobBytes;
        out.blobs.push_back(sec);
      } else {
        continue;
      }
      sec->address = alignTo(*end, uint64_t(1) << sec->alignShift);
      *end = sec->address + sec->size;
    }
  }
}

void Layouter::run(uint64_t firstAddress) {
  collectSections();
  collectInitFini(init);
  collectInitFini(fini);
  collectSynthetic();
  collectTls();
  assign(firstAddress);
  finishRanges();
  placeUnmapped();
}

ImageLayout layoutImage(Ctx &ctx, uint64_t firstAddress) {
  ImageLayout out;
  Layouter(ctx, out).run(firstAddress);
  return out;
}

} // namespace lld::nos
