set(LLVM_LINK_COMPONENTS support)

add_tsuki_library(tsukiToolingInclusions
  HeaderAnalysis.cpp
  HeaderIncludes.cpp
  IncludeStyle.cpp

  LINK_LIBS
  tsukiBasic
  tsukiLex
  tsukiToolingCore
  )

  add_subdirectory(Stdlib)
