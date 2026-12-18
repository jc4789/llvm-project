set(LLVM_LINK_COMPONENTS
  Support
  TargetParser
  )

add_tsuki_library(tsukiCrossTU
  CrossTranslationUnit.cpp

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiDriver
  tsukiFrontend
  tsukiUnifiedSymbolResolution
  )
