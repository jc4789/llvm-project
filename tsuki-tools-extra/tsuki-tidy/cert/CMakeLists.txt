set(LLVM_LINK_COMPONENTS
  support
  FrontendOpenMP
  )

add_tsuki_library(tsukiTidyCERTModule STATIC
  CERTTidyModule.cpp

  LINK_LIBS
  tsukiTidy
  tsukiTidyBugproneModule
  tsukiTidyConcurrencyModule
  tsukiTidyGoogleModule
  tsukiTidyMiscModule
  tsukiTidyModernizeModule
  tsukiTidyPerformanceModule
  tsukiTidyReadabilityModule
  tsukiTidyUtils

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyCERTModule
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiLex
  )
