set(LLVM_LINK_COMPONENTS
  Core
  Option
  Support
  TargetParser
  )

add_tsuki_library(tsukiDependencyScanning
  DependencyGraph.cpp
  DependencyScanningFilesystem.cpp
  DependencyScanningService.cpp
  DependencyScanningWorker.cpp
  DependencyScanningUtils.cpp
  DependencyScannerImpl.cpp
  InProcessModuleCache.cpp
  ModuleDepCollector.cpp

  DEPENDS
  TsukiDriverOptions

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiFrontend
  tsukiLex
  tsukiSerialization
  ${LLVM_PTHREAD_LIB}
  )
