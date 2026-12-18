set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_subdirectory(ConfusableTable)

setup_host_tool(tsuki-tidy-confusable-chars-gen TSUKI_TIDY_CONFUSABLE_CHARS_GEN tsuki_tidy_confusable_chars_gen tsuki_tidy_confusable_chars_gen_target)

include_directories(BEFORE "${CMAKE_CURRENT_SOURCE_DIR}/../../include-cleaner/include")

add_custom_command(
    OUTPUT Confusables.inc
    COMMAND ${tsuki_tidy_confusable_chars_gen} ${CMAKE_CURRENT_SOURCE_DIR}/ConfusableTable/confusables.txt ${CMAKE_CURRENT_BINARY_DIR}/Confusables.inc
    DEPENDS ${tsuki_tidy_confusable_chars_gen_target} ConfusableTable/confusables.txt)

add_custom_target(genconfusable DEPENDS Confusables.inc)
set_target_properties(genconfusable PROPERTIES FOLDER "Tsuki Tools Extra/Sourcegenning")

add_tsuki_library(tsukiTidyMiscModule STATIC
  AnonymousNamespaceInHeaderCheck.cpp
  ConfusableIdentifierCheck.cpp
  ConstCorrectnessCheck.cpp
  CoroutineHostileRAIICheck.cpp
  DefinitionsInHeadersCheck.cpp
  ExplicitConstructorCheck.cpp
  HeaderIncludeCycleCheck.cpp
  IncludeCleanerCheck.cpp
  MiscTidyModule.cpp
  MisleadingBidirectionalCheck.cpp
  MisleadingIdentifierCheck.cpp
  MisplacedConstCheck.cpp
  MultipleInheritanceCheck.cpp
  NewDeleteOverloadsCheck.cpp
  NoRecursionCheck.cpp
  NonCopyableObjectsCheck.cpp
  NonPrivateMemberVariablesInClassesCheck.cpp
  OverrideWithDifferentVisibilityCheck.cpp
  PredictableRandCheck.cpp
  RedundantExpressionCheck.cpp
  StaticAssertCheck.cpp
  StaticInitializationCycleCheck.cpp
  ThrowByValueCatchByReferenceCheck.cpp
  UnconventionalAssignOperatorCheck.cpp
  UniqueptrResetReleaseCheck.cpp
  UnusedAliasDeclsCheck.cpp
  UnusedParametersCheck.cpp
  UnusedUsingDeclsCheck.cpp
  UseAnonymousNamespaceCheck.cpp
  UseInternalLinkageCheck.cpp

  LINK_LIBS
  tsukiTidy
  tsukiTidyUtils

  DEPENDS
  omp_gen
  genconfusable
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyMiscModule
  PRIVATE
  tsukiAnalysis
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiFormat
  tsukiLex
  tsukiSerialization
  tsukiTooling
  tsukiToolingInclusions
  tsukiToolingInclusionsStdlib
  )
target_link_libraries(tsukiTidyMiscModule
  PRIVATE
  tsukiIncludeCleaner
  )
