# This is a no-op for building files in this dir, but is inherited by subdirs.
include_directories(${CMAKE_CURRENT_SOURCE_DIR})
include_directories(${CMAKE_CURRENT_BINARY_DIR})

add_subdirectory(support)

# Configure the Features.inc file.
if (NOT DEFINED TSUKID_BUILD_XPC)
  if("${CMAKE_SYSTEM_NAME}" MATCHES "Darwin")
    set(TSUKID_BUILD_XPC_DEFAULT ON)
  else ()
    set(TSUKID_BUILD_XPC_DEFAULT OFF)
  endif ()

  llvm_canonicalize_cmake_booleans(TSUKID_BUILD_XPC_DEFAULT)

  set(TSUKID_BUILD_XPC ${TSUKID_BUILD_XPC_DEFAULT} CACHE BOOL "Build XPC Support For Tsukid." FORCE)
  unset(TSUKID_BUILD_XPC_DEFAULT)
endif ()

# This involves generating and compiling large source files, which can run into toolchain limitations.
option(TSUKID_DECISION_FOREST "Enable decision forest model for ranking code completion items" ON)
option(TSUKID_MALLOC_TRIM "Call malloc_trim(3) periodically in Tsukid. (only takes effect when using glibc)" ON)
# -DTSUKI_TIDY_CHECKS=Off avoids a dependency on tsuki-tidy, reducing rebuilds.
option(TSUKID_TIDY_CHECKS "Link all tsuki-tidy checks into tsukid" ON)

llvm_canonicalize_cmake_booleans(
  TSUKID_BUILD_XPC
  TSUKID_ENABLE_REMOTE
  ENABLE_GRPC_REFLECTION
  TSUKID_MALLOC_TRIM
  TSUKID_TIDY_CHECKS
  LLVM_ENABLE_ZLIB
  TSUKID_DECISION_FOREST
)

configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/Features.inc.in
  ${CMAKE_CURRENT_BINARY_DIR}/Features.inc
)

set(LLVM_LINK_COMPONENTS
  Support
  AllTargetsInfos
  FrontendOpenMP
  Option
  TargetParser
  )

set(COMPLETIONMODEL_SOURCES)
if(TSUKID_DECISION_FOREST)
  include(${CMAKE_CURRENT_SOURCE_DIR}/quality/CompletionModel.cmake)
  gen_decision_forest(${CMAKE_CURRENT_SOURCE_DIR}/quality/model CompletionModel tsuki::tsukid::Example)
  list(APPEND COMPLETIONMODEL_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/CompletionModel.cpp)
endif()

if(MSVC AND NOT TSUKI_CL)
 set_source_files_properties(CompileCommands.cpp PROPERTIES COMPILE_FLAGS -wd4130) # disables C4130: logical operation on address of string constant
endif()

include_directories(BEFORE "${CMAKE_CURRENT_BINARY_DIR}/../tsuki-tidy")
include_directories(BEFORE "${CMAKE_CURRENT_SOURCE_DIR}/../include-cleaner/include")

add_tsuki_library(tsukiDaemon STATIC
  AST.cpp
  ASTSignals.cpp
  TsukidLSPServer.cpp
  TsukidServer.cpp
  CodeComplete.cpp
  CodeCompletionStrings.cpp
  CollectMacros.cpp
  CompileCommands.cpp
  Compiler.cpp
  Config.cpp
  ConfigCompile.cpp
  ConfigProvider.cpp
  ConfigYAML.cpp
  DecisionForest.cpp
  Diagnostics.cpp
  DraftStore.cpp
  DumpAST.cpp
  ExpectedTypes.cpp
  FeatureModule.cpp
  Feature.cpp
  FindSymbols.cpp
  FindTarget.cpp
  FileDistance.cpp
  Format.cpp
  FS.cpp
  FuzzyMatch.cpp
  GlobalCompilationDatabase.cpp
  Headers.cpp
  HeaderSourceSwitch.cpp
  Hover.cpp
  IncludeCleaner.cpp
  IncludeFixer.cpp
  InlayHints.cpp
  JSONTransport.cpp
  ModulesBuilder.cpp
  PathMapping.cpp
  ProjectModules.cpp
  Protocol.cpp
  Quality.cpp
  ParsedAST.cpp
  Preamble.cpp
  RIFF.cpp
  Selection.cpp
  SemanticHighlighting.cpp
  SemanticSelection.cpp
  SourceCode.cpp
  SymbolDocumentation.cpp
  SystemIncludeExtractor.cpp
  TidyProvider.cpp
  TUScheduler.cpp
  URI.cpp
  XRefs.cpp
  ${COMPLETIONMODEL_SOURCES}

  index/Background.cpp
  index/BackgroundIndexLoader.cpp
  index/BackgroundIndexStorage.cpp
  index/BackgroundQueue.cpp
  index/BackgroundRebuild.cpp
  index/CanonicalIncludes.cpp
  index/FileIndex.cpp
  index/Index.cpp
  index/IndexAction.cpp
  index/MemIndex.cpp
  index/Merge.cpp
  index/ProjectAware.cpp
  index/Ref.cpp
  index/Relation.cpp
  index/Serialization.cpp
  index/StdLib.cpp
  index/Symbol.cpp
  index/SymbolCollector.cpp
  index/SymbolID.cpp
  index/SymbolLocation.cpp
  index/SymbolOrigin.cpp
  index/YAMLSerialization.cpp

  index/dex/Dex.cpp
  index/dex/Iterator.cpp
  index/dex/PostingList.cpp
  index/dex/Trigram.cpp

  refactor/InsertionPoint.cpp
  refactor/Rename.cpp
  refactor/Tweak.cpp

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

# Include generated CompletionModel headers.
target_include_directories(tsukiDaemon PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
)

tsuki_target_link_libraries(tsukiDaemon
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiDependencyScanning
  tsukiDriver
  tsukiOptions
  tsukiFormat
  tsukiFrontend
  tsukiIndex
  tsukiLex
  tsukiSema
  tsukiSerialization
  tsukiTooling
  tsukiToolingCore
  tsukiToolingInclusions
  tsukiToolingInclusionsStdlib
  tsukiToolingSyntax
  tsukiUnifiedSymbolResolution
  )

target_link_libraries(tsukiDaemon
  PRIVATE
  ${LLVM_PTHREAD_LIB}

  tsukiIncludeCleaner
  tsukiTidy
  tsukiTidyUtils

  tsukidSupport
  )
if(TSUKID_TIDY_CHECKS)
  target_link_libraries(tsukiDaemon PRIVATE ${ALL_TSUKI_TIDY_CHECKS})
endif()

add_subdirectory(refactor/tweaks)
if ("${CMAKE_SYSTEM_NAME}" STREQUAL "Linux")
  # FIXME: Make fuzzer not use linux-specific APIs, build it everywhere.
  add_subdirectory(fuzzer)
endif()
add_subdirectory(tool)
add_subdirectory(indexer)
add_subdirectory(remap)

if (LLVM_INCLUDE_BENCHMARKS)
  add_subdirectory(benchmarks)
endif()
if ( TSUKID_BUILD_XPC )
  add_subdirectory(xpc)
endif ()

if (TSUKID_ENABLE_REMOTE)
  include(AddGRPC)
endif()

option(TSUKID_BUILD_DEXP "Build the dexp tool as part of Tsukid" ON)
llvm_canonicalize_cmake_booleans(TSUKID_BUILD_DEXP)

if(TSUKI_INCLUDE_TESTS)
  add_subdirectory(test)
  add_subdirectory(unittests)
endif()

# FIXME(kirillbobyrev): Document this in the LLVM docs once remote index is stable.
option(TSUKID_ENABLE_REMOTE "Use gRPC library to enable remote index support for Tsukid" OFF)
set(GRPC_INSTALL_PATH "" CACHE PATH "Path to gRPC library manual installation.")

add_subdirectory(index/remote)

if(TSUKID_BUILD_DEXP)
  add_subdirectory(index/dex/dexp)
endif()
