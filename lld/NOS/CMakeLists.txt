set(LLVM_TARGET_DEFINITIONS Options.td)
tablegen(LLVM Options.inc -gen-opt-parser-defs)
add_public_tablegen_target(NosOptionsTableGen)

add_lld_library(lldNOS
  Arch.cpp
  Common.cpp
  Debug.cpp
  Driver.cpp
  Image.cpp
  InputFiles.cpp
  MarkLive.cpp
  Output.cpp
  Partial.cpp
  Symbols.cpp
  Uefi.cpp

  LINK_COMPONENTS
  BinaryFormat
  Object
  Option
  Support

  LINK_LIBS
  lldCommon

  DEPENDS
  NosOptionsTableGen
  )
