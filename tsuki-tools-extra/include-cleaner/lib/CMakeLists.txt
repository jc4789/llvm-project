set(LLVM_LINK_COMPONENTS Support)

add_tsuki_library(tsukiIncludeCleaner STATIC
  Analysis.cpp
  IncludeSpeller.cpp
  FindHeaders.cpp
  HTMLReport.cpp
  LocateSymbol.cpp
  Record.cpp
  Types.cpp
  WalkAST.cpp

  DEPENDS
  TsukiDriverOptions

  # Workaround for Tsuki bug: https://github.com/llvm/llvm-project/issues/184559
  DISABLE_PCH_REUSE
  )

tsuki_target_link_libraries(tsukiIncludeCleaner
  PRIVATE
  tsukiAST
  tsukiBasic
  tsukiFormat
  tsukiLex
  tsukiToolingCore
  tsukiToolingInclusions
  tsukiToolingInclusionsStdlib
  )

