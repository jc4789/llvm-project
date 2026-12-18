set(LLVM_LINK_COMPONENTS
  support
  )

add_tsuki_library(tsukiIncludeFixer STATIC
  IncludeFixer.cpp
  IncludeFixerContext.cpp
  InMemorySymbolIndex.cpp
  FuzzySymbolIndex.cpp
  SymbolIndexManager.cpp
  YamlSymbolIndex.cpp

  LINK_LIBS
  findAllSymbols

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiIncludeFixer
  PRIVATE
  tsukiAST
  tsukiBasic
  tsukiFormat
  tsukiFrontend
  tsukiLex
  tsukiParse
  tsukiSema
  tsukiSerialization
  tsukiTooling
  tsukiToolingCore
  )

add_subdirectory(plugin)
add_subdirectory(tool)
add_subdirectory(find-all-symbols)
