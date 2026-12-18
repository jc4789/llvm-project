set(LLVM_LINK_COMPONENTS Support)

add_tsuki_library(tsukiToolingSyntax
  BuildTree.cpp
  ComputeReplacements.cpp
  Nodes.cpp
  Mutations.cpp
  TokenBufferTokenManager.cpp
  Synthesis.cpp
  Tokens.cpp
  Tree.cpp

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiFrontend
  tsukiLex
  tsukiToolingCore

  DEPENDS
  omp_gen
  )
