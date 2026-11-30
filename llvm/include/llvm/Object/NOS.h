//===- NOS.h - Nocturne .NOS/.NOBJ object and image reader ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 64-bit .NOS image (.NOS / .NLIB / .NDRV / .NKRN) and .NOBJ object reader
// implementing docs/nos.md and llvm/BinaryFormat/nos.h.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_OBJECT_NOS_H
#define LLVM_OBJECT_NOS_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/Object/ObjectFile.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/Error.h"
#include "llvm/TargetParser/SubtargetFeature.h"
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <type_traits>
#include <vector>

namespace llvm {
namespace object {

/// Overflow-safe range check: [Offset, Offset + Bytes) lies within [0, Limit).
inline bool checkNOSRange(uint64_t Limit, uint64_t Offset, uint64_t Bytes) {
  return Offset <= Limit && Bytes <= Limit - Offset;
}

/// Overflow-safe array range check for a strided table of Count entries.
inline bool checkNOSArrayRange(uint64_t Limit, uint64_t Offset, uint64_t Count,
                               uint64_t EntryBytes, uint64_t MinEntryBytes) {
  if (EntryBytes != 0 && EntryBytes < MinEntryBytes)
    return false;
  if (Count == 0)
    return Offset <= Limit;
  if (EntryBytes < MinEntryBytes)
    return false;
  if (Count > UINT64_MAX / EntryBytes)
    return false;
  return checkNOSRange(Limit, Offset, Count * EntryBytes);
}

/// Read an all-uint64_t little-endian structure from unaligned memory safely.
template <typename T> inline T readNOSStruct(const uint8_t *Ptr) {
  static_assert(std::is_trivially_copyable_v<T>, "NOS struct must be trivial");
  static_assert(sizeof(T) % sizeof(uint64_t) == 0,
                "NOS struct must consist of 64-bit fields");
  constexpr size_t NumWords = sizeof(T) / sizeof(uint64_t);
  uint64_t Words[NumWords];
  for (size_t I = 0; I < NumWords; ++I)
    Words[I] = support::endian::read64le(Ptr + I * sizeof(uint64_t));
  T Out;
  std::memcpy(&Out, Words, sizeof(T));
  return Out;
}

inline DataRefImpl makeNOSDataRef(uint64_t Index) {
  DataRefImpl Ref;
  Ref.d.a = static_cast<uint32_t>(Index & 0xFFFFFFFFULL);
  Ref.d.b = static_cast<uint32_t>(Index >> 32);
  return Ref;
}

inline uint64_t getNOSDataRefIndex(DataRefImpl Ref) {
  return (static_cast<uint64_t>(Ref.d.b) << 32) |
         static_cast<uint64_t>(Ref.d.a);
}

/// Common ObjectFile base for 64-bit .NOBJ objects and .NOS images.
class LLVM_ABI NOSObjectFileBase : public ObjectFile {
protected:
  NOSObjectFileBase(unsigned int Type, MemoryBufferRef Source)
      : ObjectFile(Type, Source) {}

  uint64_t getCommonSymbolSizeImpl(DataRefImpl Symb) const override {
    return 0;
  }
  bool isSectionCompressed(DataRefImpl Sec) const override { return false; }
  bool isDebugSection(DataRefImpl Sec) const override { return false; }

public:
  bool is64Bit() const override { return true; }
  uint8_t getBytesInAddress() const override { return 8; }
  StringRef getFileFormatName() const override;
  Triple::ArchType getArch() const override;
  Triple::OSType getOS() const override { return Triple::Nocturne; }
  Expected<SubtargetFeatures> getFeatures() const override;
  std::optional<StringRef> tryGetCPUName() const override {
    return StringRef("x86-64-v4");
  }

  virtual uint64_t getNOSKind() const = 0;
  virtual uint64_t getNOSMachine() const = 0;
  virtual ArrayRef<uint64_t> getNOSFeatures() const = 0;
  virtual uint64_t getSymbolSize(DataRefImpl Symb) const = 0;
  virtual StringRef getSymbolShape(DataRefImpl Symb) const = 0;
  virtual int64_t getRelocationAddend(DataRefImpl Rel) const = 0;
  virtual bool isSectionWritable(DataRefImpl Sec) const = 0;
  virtual bool isSectionExecutable(DataRefImpl Sec) const = 0;
  virtual Expected<std::vector<nos_obj_unwind>> getUnwindTable() const = 0;

  static bool classof(const Binary *V) {
    return V->isNOSObject() || V->isNOSImage();
  }
};

/// Reader for relocatable .NOBJ object files (NOS_KIND_OBJECT).
class LLVM_ABI NOSObjectFile : public NOSObjectFileBase {
public:
  NOSObjectFile(MemoryBufferRef Source, Error &Err);

  static Expected<std::unique_ptr<NOSObjectFile>> create(MemoryBufferRef Source);

  const nos_object_head &getHeader() const { return Head; }
  uint64_t getNOSKind() const override { return Head.kind; }
  uint64_t getNOSMachine() const override { return Head.machine; }
  ArrayRef<uint64_t> getNOSFeatures() const override { return Features; }

  StringRef getStringTable() const { return Strings; }
  StringRef getShapeTable() const { return Shapes; }
  uint64_t getUnitCount() const { return Head.unit_count; }

  uint64_t getNumberOfNOSChunks() const { return Chunks.size(); }
  const nos_chunk &getNOSChunk(uint64_t Index) const { return Chunks[Index]; }
  ArrayRef<nos_chunk> getNOSChunks() const { return Chunks; }
  StringRef getNOSChunkName(uint64_t Index) const;
  ArrayRef<uint8_t> getNOSChunkData(uint64_t Index) const;

  uint64_t getNumberOfNOSSymbols() const { return Symbols.size(); }
  const nos_symbol &getNOSSymbol(uint64_t Index) const {
    return Symbols[Index];
  }
  ArrayRef<nos_symbol> getNOSSymbols() const { return Symbols; }
  StringRef getNOSSymbolName(uint64_t Index) const;
  StringRef getNOSSymbolShape(uint64_t Index) const;
  StringRef getSymbolShape(uint64_t Index) const {
    return getNOSSymbolShape(Index);
  }

  uint64_t getNumberOfNOSRelocations() const { return Relocations.size(); }
  const nos_relocation &getNOSRelocation(uint64_t Index) const {
    return Relocations[Index];
  }
  ArrayRef<nos_relocation> getNOSRelocations() const { return Relocations; }
  ArrayRef<nos_relocation> getNOSChunkRelocations(uint64_t ChunkIndex) const;

  uint64_t getNumberOfNOSImports() const { return Imports.size(); }
  const nos_obj_import &getNOSImport(uint64_t Index) const {
    return Imports[Index];
  }
  ArrayRef<nos_obj_import> getNOSImports() const { return Imports; }
  StringRef getNOSImportLibrary(uint64_t Index) const;

  uint64_t getSymbolSize(DataRefImpl Symb) const override;
  StringRef getSymbolShape(DataRefImpl Symb) const override;
  int64_t getRelocationAddend(DataRefImpl Rel) const override;
  bool isSectionWritable(DataRefImpl Sec) const override;
  bool isSectionExecutable(DataRefImpl Sec) const override;
  Expected<std::vector<nos_obj_unwind>> getUnwindTable() const override;

  // SymbolicFile / ObjectFile overrides
  void moveSymbolNext(DataRefImpl &Symb) const override;
  Expected<StringRef> getSymbolName(DataRefImpl Symb) const override;
  Expected<uint64_t> getSymbolAddress(DataRefImpl Symb) const override;
  uint64_t getSymbolValueImpl(DataRefImpl Symb) const override;
  Expected<uint32_t> getSymbolFlags(DataRefImpl Symb) const override;
  Expected<SymbolRef::Type> getSymbolType(DataRefImpl Symb) const override;
  Expected<section_iterator> getSymbolSection(DataRefImpl Symb) const override;
  basic_symbol_iterator symbol_begin() const override;
  basic_symbol_iterator symbol_end() const override;

  void moveSectionNext(DataRefImpl &Sec) const override;
  Expected<StringRef> getSectionName(DataRefImpl Sec) const override;
  uint64_t getSectionAddress(DataRefImpl Sec) const override;
  uint64_t getSectionIndex(DataRefImpl Sec) const override;
  uint64_t getSectionSize(DataRefImpl Sec) const override;
  Expected<ArrayRef<uint8_t>>
  getSectionContents(DataRefImpl Sec) const override;
  uint64_t getSectionAlignment(DataRefImpl Sec) const override;
  bool isSectionText(DataRefImpl Sec) const override;
  bool isSectionData(DataRefImpl Sec) const override;
  bool isSectionBSS(DataRefImpl Sec) const override;
  bool isSectionVirtual(DataRefImpl Sec) const override;
  bool isBerkeleyText(DataRefImpl Sec) const override;
  bool isBerkeleyData(DataRefImpl Sec) const override;
  relocation_iterator section_rel_begin(DataRefImpl Sec) const override;
  relocation_iterator section_rel_end(DataRefImpl Sec) const override;
  section_iterator section_begin() const override;
  section_iterator section_end() const override;

  void moveRelocationNext(DataRefImpl &Rel) const override;
  uint64_t getRelocationOffset(DataRefImpl Rel) const override;
  symbol_iterator getRelocationSymbol(DataRefImpl Rel) const override;
  uint64_t getRelocationType(DataRefImpl Rel) const override;
  void getRelocationTypeName(DataRefImpl Rel,
                             SmallVectorImpl<char> &Result) const override;

  bool isRelocatableObject() const override { return true; }

  static bool classof(const Binary *V) { return V->isNOSObject(); }

private:
  nos_object_head Head = {};
  std::vector<uint64_t> Features;
  StringRef Strings;
  StringRef Shapes;
  std::vector<nos_chunk> Chunks;
  std::vector<nos_symbol> Symbols;
  std::vector<nos_relocation> Relocations;
  std::vector<nos_obj_import> Imports;
};

/// Reader for linked .NOS images (.NOS / .NLIB / .NDRV / .NKRN).
class LLVM_ABI NOSImageFile : public NOSObjectFileBase {
public:
  struct AddressMapEntry {
    nos_address_map Header;
    ArrayRef<uint8_t> Bits;
  };

  NOSImageFile(MemoryBufferRef Source, Error &Err);

  static Expected<std::unique_ptr<NOSImageFile>> create(MemoryBufferRef Source);

  const nos_image_head &getHeader() const { return Head; }
  uint64_t getNOSKind() const override { return Head.kind; }
  uint64_t getNOSMachine() const override { return Head.machine; }
  ArrayRef<uint64_t> getNOSFeatures() const override { return Features; }

  StringRef getImageName() const { return ImageName; }
  StringRef getStringTable() const { return Strings; }
  StringRef getShapeTable() const { return Shapes; }

  ArrayRef<nos_region> getRegions() const { return Regions; }
  ArrayRef<nos_table> getTables() const { return Tables; }
  const nos_table *findTable(uint64_t Kind) const;

  ArrayRef<AddressMapEntry> getAddressMaps() const { return AddressMaps; }
  ArrayRef<uint64_t> getAddressList() const { return AddressList; }
  ArrayRef<nos_library> getLibraries() const { return Libraries; }
  ArrayRef<nos_import> getImports() const { return Imports; }
  ArrayRef<nos_export> getExports() const { return Exports; }
  ArrayRef<nos_export_index> getExportIndex() const { return ExportIndex; }
  ArrayRef<nos_forward> getForwards() const { return Forwards; }
  const std::optional<nos_thread> &getThreadInfo() const { return ThreadInfo; }
  ArrayRef<uint64_t> getConstructors() const { return Constructors; }
  ArrayRef<nos_unwind> getUnwindEntries() const { return UnwindEntries; }
  ArrayRef<nos_unwind_frame> getUnwindDescs() const { return UnwindDescs; }
  ArrayRef<nos_attached> getAttached() const { return Attached; }
  const std::optional<nos_debug_id> &getDebugID() const { return DebugID; }
  const std::optional<nos_provenance> &getProvenance() const {
    return Provenance;
  }
  const std::optional<nos_driver> &getDriverInfo() const { return DriverInfo; }
  ArrayRef<nos_kernel> getKernelEntries() const { return KernelEntries; }

  StringRef getNOSString(uint64_t Offset, uint64_t Bytes) const;
  StringRef getNOSShape(uint64_t Offset, uint64_t Bytes) const;
  StringRef getImportShape(uint64_t Index) const;
  StringRef getExportShape(uint64_t Index) const;
  StringRef getForwardShape(uint64_t Index) const;
  Expected<ArrayRef<uint8_t>> getImageBytes(uint64_t Offset,
                                            uint64_t Bytes) const;
  Expected<ArrayRef<uint8_t>> getAttachedData(uint64_t Index) const;

  uint64_t getSymbolSize(DataRefImpl Symb) const override;
  StringRef getSymbolShape(DataRefImpl Symb) const override;
  int64_t getRelocationAddend(DataRefImpl Rel) const override;
  bool isSectionWritable(DataRefImpl Sec) const override;
  bool isSectionExecutable(DataRefImpl Sec) const override;
  Expected<std::vector<nos_obj_unwind>> getUnwindTable() const override;
  Expected<uint64_t> getStartAddress() const override;

  // SymbolicFile / ObjectFile overrides
  void moveSymbolNext(DataRefImpl &Symb) const override;
  Expected<StringRef> getSymbolName(DataRefImpl Symb) const override;
  Expected<uint64_t> getSymbolAddress(DataRefImpl Symb) const override;
  uint64_t getSymbolValueImpl(DataRefImpl Symb) const override;
  Expected<uint32_t> getSymbolFlags(DataRefImpl Symb) const override;
  Expected<SymbolRef::Type> getSymbolType(DataRefImpl Symb) const override;
  Expected<section_iterator> getSymbolSection(DataRefImpl Symb) const override;
  basic_symbol_iterator symbol_begin() const override;
  basic_symbol_iterator symbol_end() const override;

  void moveSectionNext(DataRefImpl &Sec) const override;
  Expected<StringRef> getSectionName(DataRefImpl Sec) const override;
  uint64_t getSectionAddress(DataRefImpl Sec) const override;
  uint64_t getSectionIndex(DataRefImpl Sec) const override;
  uint64_t getSectionSize(DataRefImpl Sec) const override;
  Expected<ArrayRef<uint8_t>>
  getSectionContents(DataRefImpl Sec) const override;
  uint64_t getSectionAlignment(DataRefImpl Sec) const override;
  bool isSectionText(DataRefImpl Sec) const override;
  bool isSectionData(DataRefImpl Sec) const override;
  bool isSectionBSS(DataRefImpl Sec) const override;
  bool isSectionVirtual(DataRefImpl Sec) const override;
  bool isBerkeleyText(DataRefImpl Sec) const override;
  bool isBerkeleyData(DataRefImpl Sec) const override;
  relocation_iterator section_rel_begin(DataRefImpl Sec) const override;
  relocation_iterator section_rel_end(DataRefImpl Sec) const override;
  section_iterator section_begin() const override;
  section_iterator section_end() const override;

  void moveRelocationNext(DataRefImpl &Rel) const override;
  uint64_t getRelocationOffset(DataRefImpl Rel) const override;
  symbol_iterator getRelocationSymbol(DataRefImpl Rel) const override;
  uint64_t getRelocationType(DataRefImpl Rel) const override;
  void getRelocationTypeName(DataRefImpl Rel,
                             SmallVectorImpl<char> &Result) const override;

  bool isRelocatableObject() const override { return false; }

  static bool classof(const Binary *V) { return V->isNOSImage(); }

private:
  struct ImageSymbol {
    StringRef Name;
    StringRef Shape;
    uint64_t Address = 0;
    uint64_t RegionIndex = NOS_NO_INDEX;
    uint32_t Flags = 0;
    SymbolRef::Type Type = SymbolRef::ST_Unknown;
  };

  nos_image_head Head = {};
  std::vector<uint64_t> Features;
  StringRef Strings;
  StringRef Shapes;
  StringRef ImageName;
  std::vector<nos_region> Regions;
  std::vector<nos_table> Tables;
  std::vector<AddressMapEntry> AddressMaps;
  std::vector<uint64_t> AddressList;
  std::vector<nos_library> Libraries;
  std::vector<nos_import> Imports;
  std::vector<nos_export> Exports;
  std::vector<nos_export_index> ExportIndex;
  std::vector<nos_forward> Forwards;
  std::optional<nos_thread> ThreadInfo;
  std::vector<uint64_t> Constructors;
  std::vector<nos_unwind> UnwindEntries;
  std::vector<nos_unwind_frame> UnwindDescs;
  std::vector<nos_attached> Attached;
  std::optional<nos_debug_id> DebugID;
  std::optional<nos_provenance> Provenance;
  std::optional<nos_driver> DriverInfo;
  std::vector<nos_kernel> KernelEntries;
  std::vector<ImageSymbol> ImageSymbols;
};

LLVM_ABI Expected<std::unique_ptr<Binary>>
createNOSBinary(MemoryBufferRef Source);

LLVM_ABI Expected<std::unique_ptr<ObjectFile>>
createNOSObjectFile(MemoryBufferRef Source);

LLVM_ABI StringRef getNOSRelocationTypeName(uint64_t Kind);
LLVM_ABI StringRef getNOSKindName(uint64_t Kind);
LLVM_ABI StringRef getNOSChunkKindName(uint64_t Kind);
LLVM_ABI StringRef getNOSRegionKindName(uint64_t Kind);
LLVM_ABI StringRef getNOSTableKindName(uint64_t Kind);

} // end namespace object
} // end namespace llvm

#endif // LLVM_OBJECT_NOS_H
