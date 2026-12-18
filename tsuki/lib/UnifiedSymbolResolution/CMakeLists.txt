set(LLVM_LINK_COMPONENTS
  Support
  )

add_tsuki_library(tsukiUnifiedSymbolResolution
  USRGeneration.cpp

  DEPENDS
  omp_gen

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiLex
  )
