set(LLVM_LINK_COMPONENTS
  support
  BitstreamReader
  FrontendOpenMP
  )
add_subdirectory(support)

add_tsuki_library(tsukiDoc STATIC
  BitcodeReader.cpp
  BitcodeWriter.cpp
  TsukiDoc.cpp
  Generators.cpp
  HTMLGenerator.cpp
  Mapper.cpp
  MDGenerator.cpp
  Representation.cpp
  Serialize.cpp
  JSONGenerator.cpp

  DEPENDS
  omp_gen
  TsukiDriverOptions
)

tsuki_target_link_libraries(tsukiDoc
  PRIVATE
  tsukiDocSupport
  tsukiAnalysis
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiFrontend
  tsukiLex
  tsukiTooling
  tsukiToolingCore
  tsukiUnifiedSymbolResolution
  )

target_link_libraries(tsukiDoc
  PRIVATE
  tsukiDocSupport
  )

add_subdirectory(tool)

if (LLVM_INCLUDE_BENCHMARKS)
  add_subdirectory(benchmarks)
endif()
