set(LLVM_LINK_COMPONENTS ${LLVM_TARGETS_TO_BUILD} Support)

add_tsuki_library(tsukiHandleCXX
  handle_cxx.cpp

  LINK_LIBS
  tsukiBasic
  tsukiCodeGen
  tsukiFrontend
  tsukiLex
  tsukiSerialization
  tsukiTooling
  )

target_include_directories(tsukiHandleCXX PRIVATE .)
