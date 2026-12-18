add_tsuki_unittest(SyntaxTests
  TreeTestBase.cpp
  BuildTreeTest.cpp
  MutationsTest.cpp
  SynthesisTest.cpp
  TreeTest.cpp
  TokensTest.cpp

  TSUKI_LIBS
  tsukiAST
  tsukiBasic
  tsukiFrontend
  tsukiLex
  tsukiSerialization
  tsukiTooling
  tsukiToolingCore
  tsukiToolingSyntax

  LINK_LIBS
  tsukiTesting
  LLVMTestingAnnotations
  LLVMTestingSupport

  LLVM_COMPONENTS
  Support
)
