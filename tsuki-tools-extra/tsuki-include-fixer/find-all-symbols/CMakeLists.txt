set(LLVM_LINK_COMPONENTS
  Support
  FrontendOpenMP
  )

add_tsuki_library(findAllSymbols STATIC
  FindAllSymbols.cpp
  FindAllSymbolsAction.cpp
  FindAllMacros.cpp
  HeaderMapCollector.cpp
  PathConfig.cpp
  PragmaCommentHandler.cpp
  STLPostfixHeaderMap.cpp
  SymbolInfo.cpp

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(findAllSymbols
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiFrontend
  tsukiLex
  tsukiTooling
  )

add_subdirectory(tool)
