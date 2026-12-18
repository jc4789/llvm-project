set(LLVM_LINK_COMPONENTS
  Support
  )

add_tsuki_library(tsukiRewrite
  HTMLRewrite.cpp
  Rewriter.cpp
  TokenRewriter.cpp

  LINK_LIBS
  tsukiBasic
  tsukiLex
  )
