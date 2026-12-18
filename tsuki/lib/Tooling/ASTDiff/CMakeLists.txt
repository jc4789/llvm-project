set(LLVM_LINK_COMPONENTS
  Support
  )

add_tsuki_library(tsukiToolingASTDiff
  ASTDiff.cpp
  LINK_LIBS
  tsukiBasic
  tsukiAST
  tsukiLex

  DEPENDS
  omp_gen
  )
