set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
)

add_tsuki_library(tsukiDynamicASTMatchers
  Diagnostics.cpp
  Marshallers.cpp
  Parser.cpp
  Registry.cpp
  VariantValue.cpp

  LINK_LIBS
  tsukiAST
  tsukiASTMatchers
  tsukiBasic

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )
