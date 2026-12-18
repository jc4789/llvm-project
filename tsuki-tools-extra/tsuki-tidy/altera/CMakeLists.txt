set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  support
  )

add_tsuki_library(tsukiTidyAlteraModule STATIC
  AlteraTidyModule.cpp
  IdDependentBackwardBranchCheck.cpp
  KernelNameRestrictionCheck.cpp
  SingleWorkItemBarrierCheck.cpp
  StructPackAlignCheck.cpp
  UnrollLoopsCheck.cpp

  LINK_LIBS
  tsukiTidy
  tsukiTidyUtils

  DEPENDS
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyAlteraModule
  PRIVATE
  tsukiAnalysis
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiLex
  )
