set(LLVM_LINK_COMPONENTS
  Core
  Support
  )

add_tsuki_library(tsukiIndex
  CommentToXML.cpp
  FileIndexRecord.cpp
  IndexBody.cpp
  IndexDecl.cpp
  IndexingAction.cpp
  IndexingContext.cpp
  IndexSymbol.cpp
  IndexTypeSourceInfo.cpp

  ADDITIONAL_HEADERS
  IndexingContext.h

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiFormat
  tsukiFrontend
  tsukiLex
  tsukiSema
  tsukiSerialization
  tsukiToolingCore
  tsukiUnifiedSymbolResolution

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )
