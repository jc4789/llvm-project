set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
)

add_tsuki_library(tsukiTransformer
  Parsing.cpp
  RangeSelector.cpp
  RewriteRule.cpp
  SourceCode.cpp
  SourceCodeBuilders.cpp
  Stencil.cpp
  Transformer.cpp

  LINK_LIBS
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiLex
  tsukiToolingCore
  tsukiToolingRefactoring

  DEPENDS
  omp_gen
  )
