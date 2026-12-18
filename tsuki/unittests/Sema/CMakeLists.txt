# SemaTests are distinct to enable fast incremental builds.
# Merging it into AllTsukiTests would result in one less
# large statically linked binary, but separating it out is
# the right tradeoff today.
add_distinct_tsuki_unittest(SemaTests
  ExternalSemaSourceTest.cpp
  CodeCompleteTest.cpp
  HeuristicResolverTest.cpp
  GslOwnerPointerInference.cpp
  SemaLookupTest.cpp
  SemaNoloadLookupTest.cpp
  TSUKI_LIBS
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiDriver
  tsukiFrontend
  tsukiParse
  tsukiSema
  tsukiSerialization
  tsukiTooling
  LINK_LIBS
  LLVMTestingAnnotations
  LLVMTestingSupport
  tsukiTesting
  LLVM_COMPONENTS
  FrontendOpenMP
  Support
  )
