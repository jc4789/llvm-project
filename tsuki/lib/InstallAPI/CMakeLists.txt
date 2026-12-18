set(LLVM_LINK_COMPONENTS
  Support
  TextAPI
  TextAPIBinaryReader
  Demangle
  Core
  )

add_tsuki_library(tsukiInstallAPI
  DiagnosticBuilderWrappers.cpp
  DirectoryScanner.cpp
  DylibVerifier.cpp
  FileList.cpp
  Frontend.cpp
  HeaderFile.cpp
  Library.cpp
  Visitor.cpp

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiLex
  )
