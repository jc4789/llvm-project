//===- InputFiles.cpp -----------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "InputFiles.h"
#include "Arch.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;
using namespace llvm::object;

namespace lld::nos {

bool Chunk::isThread() const {
  return nos_rule_chunk(kind())->flags & NOS_CHUNK_RULE_THREAD;
}

std::string Chunk::describe() const {
  return file->path + " の塊 " + std::to_string(index) + "（" +
         getNOSChunkKindName(kind()) + "）";
}

Chunk *keptChunk(Chunk *c) {
  while (c->kept)
    c = c->kept;
  return c;
}

Chunk *placed(Chunk *c) {
  c = keptChunk(c);
  return c->common ? c->common : c;
}

std::string describeSymbol(const ObjectInput &file, uint64_t symbol) {
  return "「" + file.name(symbol).str() + "」（" + file.path + "）";
}

std::string describeRelocation(const Chunk &c, const nos_relocation &r) {
  std::string s;
  raw_string_ostream os(s);
  os << c.describe() << " の位置 " << format_hex(r.offset, 0) << "（"
     << getNOSRelocationKindName(r.kind) << "）";
  return s;
}

ObjectInput *addObject(StringRef path, NOSFile f) {
  auto obj = std::make_unique<ObjectInput>(std::move(f));
  ObjectInput &o = *obj;
  o.path = path.str();
  o.order = ctx.objects.size();
  o.architecture = o.file.architectureName(0);
  if (!findArch(o.architecture)) {
    error(path + "：アーキテクチャー「" + o.architecture +
          "」を、このリンカーは知らない");
    return nullptr;
  }
  o.branchTargets =
      o.file.architectures()[0].flags & NOS_ARCHITECTURE_BRANCH_TARGETS;
  o.symbols = o.file.table<nos_symbol>(NOS_TABLE_SYMBOLS);
  o.imports = o.file.table<nos_obj_import>(NOS_TABLE_OBJECT_IMPORTS);
  o.paths = o.file.table<nos_obj_path>(NOS_TABLE_OBJECT_PATHS);

  NOSSpan<nos_chunk> raw = o.file.table<nos_chunk>(NOS_TABLE_CHUNKS);
  o.unitBase = ctx.units;
  o.chunks.resize(raw.size());
  for (uint64_t i = 0; i < raw.size(); ++i) {
    Chunk &c = o.chunks[i];
    c.file = &o;
    c.index = i;
    c.raw = &raw[i];
    c.unit = o.unitBase + c.raw->unit;
    o.unitCount = std::max(o.unitCount, c.raw->unit + 1);
    if (nos_rule_chunk(c.kind())->flags & NOS_CHUNK_RULE_CONTENT)
      c.data = o.file.chunkData(*c.raw);
    c.relocations = o.file.chunkRelocations(*c.raw);
    c.features = o.file.names(c.raw->feature_first, c.raw->feature_count);
  }
  ctx.units += o.unitCount;
  o.targets.resize(o.symbols.size());
  ctx.objects.push_back(std::move(obj));
  return &o;
}

/// オブジェクトの中間表現の翻訳単位を、リンクの時の最適化の入力に足す。
static void addIR(StringRef path, const NOSFile &f) {
  NOSSpan<nos_obj_ir> entries = f.table<nos_obj_ir>(NOS_TABLE_OBJECT_IR);
  for (uint64_t i = 0; i < entries.size(); ++i) {
    auto ir = std::make_unique<IRInput>(f);
    ir->path = (path + "（中間表現 " + Twine(i) + "）").str();
    ir->architecture = f.architectureName(0);
    ir->module = f.bytes(entries[i].data_offset, entries[i].bytes);
    ir->position = ctx.objects.size();
    ctx.irInputs.push_back(std::move(ir));
  }
}

static void addLibrary(StringRef path, NOSFile f) {
  auto lib = std::make_unique<LibraryInput>(std::move(f));
  lib->path = path.str();
  lib->name = lib->file.name();
  ctx.libraries.push_back(std::move(lib));
}

void addInputFile(StringRef path) {
  ErrorOr<std::unique_ptr<MemoryBuffer>> mb =
      MemoryBuffer::getFile(path, /*IsText=*/false,
                            /*RequiresNullTerminator=*/false);
  if (std::error_code ec = mb.getError()) {
    error(path + "：開けない：" + ec.message());
    return;
  }
  MemoryBufferRef ref = (*mb)->getMemBufferRef();
  ctx.buffers.push_back(std::move(*mb));
  Expected<NOSFile> f = NOSFile::read(ref);
  if (!f) {
    error(toString(f.takeError()));
    return;
  }
  switch (f->kind()) {
  case NOS_KIND_OBJECT:
    addIR(path, *f);
    // 中間表現だけのオブジェクトは、ネイティブの入力にならない（compileIR が組んだ物を足す）。中間表現も塊も無い
    // オブジェクト（中身の無い翻訳単位）は入力で、部分リンクの出力も中身の無いオブジェクトになる。
    if (f->table<nos_obj_ir>(NOS_TABLE_OBJECT_IR).empty() ||
        !f->table<nos_chunk>(NOS_TABLE_CHUNKS).empty() ||
        !f->table<nos_symbol>(NOS_TABLE_SYMBOLS).empty())
      addObject(path, std::move(*f));
    return;
  case NOS_KIND_LIBRARY:
  case NOS_KIND_KERNEL:
    addLibrary(path, std::move(*f));
    return;
  default:
    error(path + "：" + getNOSKindName(f->kind()) +
          " のファイルは入力にならない（入力は .NOBJ と、インポートの相手の .NLIB と .NKRN）");
  }
}

} // namespace lld::nos
