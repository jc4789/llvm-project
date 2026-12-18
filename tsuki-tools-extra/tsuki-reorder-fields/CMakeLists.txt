set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  support
)

add_tsuki_library(tsukiReorderFields STATIC
  Designator.cpp
  ReorderFieldsAction.cpp

  DEPENDS
  omp_gen
  TsukiDriverOptions
)

tsuki_target_link_libraries(tsukiReorderFields
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiIndex
  tsukiLex
  tsukiSerialization
  tsukiToolingCore
  )

add_subdirectory(tool)
