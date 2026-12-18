add_subdirectory(Dynamic)

set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
)

add_tsuki_library(tsukiASTMatchers
  ASTMatchFinder.cpp
  ASTMatchersInternal.cpp
  LowLevelHelpers.cpp

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiLex

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )
