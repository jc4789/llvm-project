# SPDX-FileCopyrightText: Nocturne contributors
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

set(LLVM_TARGET_DEFINITIONS Options.td)
tablegen(LLVM Options.inc -gen-opt-parser-defs)
add_public_tablegen_target(NOSOptionsTableGen)

add_lld_library(lldNOS
  Declarations.cpp
  Driver.cpp
  Images.cpp
  InputFiles.cpp
  Layout.cpp
  MarkLive.cpp
  Partial.cpp
  Relocations.cpp
  Symbols.cpp
  Synthetic.cpp
  Uefi.cpp
  Unwind.cpp
  Writer.cpp

  LINK_COMPONENTS
  BinaryFormat
  Object
  Option
  Support
  TargetParser

  LINK_LIBS
  lldCommon

  DEPENDS
  NOSOptionsTableGen
  )
