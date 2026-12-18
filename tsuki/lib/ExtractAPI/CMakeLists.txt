set(LLVM_LINK_COMPONENTS
  Support
  TargetParser
  )

add_tsuki_library(tsukiExtractAPI
  API.cpp
  APIIgnoresList.cpp
  ExtractAPIConsumer.cpp
  DeclarationFragments.cpp
  Serialization/SymbolGraphSerializer.cpp
  TypedefUnderlyingTypeResolver.cpp

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiFrontend
  tsukiInstallAPI
  tsukiLex
  tsukiUnifiedSymbolResolution
  )
