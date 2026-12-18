set(LLVM_LINK_COMPONENTS
  Support
  )

add_tsuki_library(tsukiRewriteFrontend
  FixItRewriter.cpp
  FrontendActions.cpp
  HTMLPrint.cpp
  InclusionRewriter.cpp
  RewriteMacros.cpp
  RewriteModernObjC.cpp
  RewriteObjC.cpp
  RewriteTest.cpp

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiEdit
  tsukiFrontend
  tsukiLex
  tsukiRewrite
  tsukiSerialization

  DEPENDS
  omp_gen
  )
