set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

if(TSUKI_BUILT_STANDALONE)
  # LLVMTestingSupport library is needed for tsuki-tidy tests.
  if (EXISTS ${LLVM_MAIN_SRC_DIR}/lib/Testing/Support
      AND NOT TARGET LLVMTestingSupport)
    add_subdirectory(${LLVM_MAIN_SRC_DIR}/lib/Testing/Support
      lib/Testing/Support)
  endif()
endif()

get_filename_component(TSUKI_LINT_SOURCE_DIR
  ${CMAKE_CURRENT_SOURCE_DIR}/../../tsuki-tidy REALPATH)
include_directories(${TSUKI_LINT_SOURCE_DIR})
include_directories(BEFORE "${CMAKE_CURRENT_SOURCE_DIR}/../../include-cleaner/include")

add_extra_unittest(TsukiTidyTests
  AddConstTest.cpp
  TsukiTidyDiagnosticConsumerTest.cpp
  TsukiTidyOptionsTest.cpp
  DeclRefExprUtilsTest.cpp
  IncludeCleanerTest.cpp
  IncludeInserterTest.cpp
  LexerUtilsTest.cpp
  GlobListTest.cpp
  GoogleModuleTest.cpp
  LLVMModuleTest.cpp
  ModernizeModuleTest.cpp
  NamespaceAliaserTest.cpp
  OptionsProviderTest.cpp
  OverlappingReplacementsTest.cpp
  UsingInserterTest.cpp
  ReadabilityModuleTest.cpp
  TransformerTsukiTidyCheckTest.cpp
  TypeTraitsTest.cpp
  )

tsuki_target_link_libraries(TsukiTidyTests
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiFrontend
  tsukiLex
  tsukiSerialization
  tsukiTooling
  tsukiToolingCore
  tsukiTransformer
  tsukiIncludeCleaner
  )
target_link_libraries(TsukiTidyTests
  PRIVATE
  tsukiTidy
  tsukiTidyAndroidModule
  tsukiTidyGoogleModule
  tsukiTidyMiscModule
  tsukiTidyLLVMModule
  tsukiTidyModernizeModule
  tsukiTidyObjCModule
  tsukiTidyReadabilityModule
  tsukiTidyUtils
  LLVMTestingAnnotations
  LLVMTestingSupport
  )

if(TSUKI_TIDY_ENABLE_QUERY_BASED_CUSTOM_CHECKS)
  target_link_libraries(TsukiTidyTests
    PRIVATE
    tsukiTidyCustomModule
    )
endif()
