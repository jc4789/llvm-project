set(LLVM_LINK_COMPONENTS
  support
  FrontendOpenMP
  )

add_tsuki_library(tsukiTidyBoostModule STATIC
  BoostTidyModule.cpp
  UseRangesCheck.cpp
  UseToStringCheck.cpp

  LINK_LIBS
  tsukiTidy
  tsukiTidyUtils

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyBoostModule
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiLex
  )
