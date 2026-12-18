set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_tsuki_library(tsukiChangeNamespace STATIC
  ChangeNamespace.cpp

  DEPENDS
  omp_gen
  TsukiDriverOptions
)

tsuki_target_link_libraries(tsukiChangeNamespace
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiFormat
  tsukiFrontend
  tsukiLex
  tsukiSerialization
  tsukiTooling
  tsukiToolingCore
  )

add_subdirectory(tool)
