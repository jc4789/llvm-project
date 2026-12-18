set(LLVM_LINK_COMPONENTS support)

add_tsuki_library(tsukiToolingCore
  Diagnostic.cpp
  Replacement.cpp

  LINK_LIBS
  tsukiBasic
  tsukiLex
  tsukiRewrite
  )
