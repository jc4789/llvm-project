set(LLVM_LINK_COMPONENTS
  lineeditor
  support
  FrontendOpenMP
  )

add_tsuki_library(tsukiQuery STATIC
  Query.cpp
  QueryParser.cpp

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiQuery
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiDynamicASTMatchers
  tsukiFrontend
  tsukiSerialization
  )

add_subdirectory(tool)
