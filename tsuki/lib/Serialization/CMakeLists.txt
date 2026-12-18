set(LLVM_LINK_COMPONENTS
  BitReader
  BitstreamReader
  Object
  Support
  TargetParser
  )


add_tsuki_library(tsukiSerialization
  ASTCommon.cpp
  ASTReader.cpp
  ASTReaderDecl.cpp
  ASTReaderStmt.cpp
  ASTWriter.cpp
  ASTWriterDecl.cpp
  ASTWriterStmt.cpp
  GeneratePCH.cpp
  GlobalModuleIndex.cpp
  InMemoryModuleCache.cpp
  ModuleCache.cpp
  ModuleFile.cpp
  ModuleFileExtension.cpp
  ModuleManager.cpp
  PCHContainerOperations.cpp
  ObjectFilePCHContainerReader.cpp
  TemplateArgumentHasher.cpp

  ADDITIONAL_HEADERS
  ASTCommon.h
  ASTReaderInternals.h

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiLex
  tsukiSema

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )
