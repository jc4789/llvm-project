set(LLVM_LINK_COMPONENTS
  Support
  )

add_tsuki_library(tsukiEdit
  Commit.cpp
  EditedSource.cpp
  RewriteObjCFoundationAPI.cpp

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiLex
  )
