set(LLVM_TARGET_DEFINITIONS Options.td)
tablegen(LLVM Options.inc -gen-opt-parser-defs)
add_public_tablegen_target(NosOptionsTableGen)

add_lld_library(lldNOS
  Driver.cpp
  InputFiles.cpp
  Layout.cpp
  MarkLive.cpp
  Partial.cpp
  Symbols.cpp
  Uefi.cpp
  Writer.cpp

  LINK_COMPONENTS
  BinaryFormat
  Option
  Support

  LINK_LIBS
  lldCommon

  DEPENDS
  NosOptionsTableGen
  )
