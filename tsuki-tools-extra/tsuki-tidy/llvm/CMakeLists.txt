set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_tsuki_library(tsukiTidyLLVMModule STATIC
  FormatvStringCheck.cpp
  HeaderGuardCheck.cpp
  IncludeOrderCheck.cpp
  LLVMTidyModule.cpp
  PreferIsaOrDynCastInConditionalsCheck.cpp
  PreferRegisterOverUnsignedCheck.cpp
  PreferStaticOverAnonymousNamespaceCheck.cpp
  RedundantCastingCheck.cpp
  TwineLocalCheck.cpp
  TypeSwitchCaseTypesCheck.cpp
  UseNewMLIROpBuilderCheck.cpp
  UseRangesCheck.cpp
  UseVectorUtilsCheck.cpp

  LINK_LIBS
  tsukiTidy
  tsukiTidyReadabilityModule
  tsukiTidyUtils

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyLLVMModule
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiLex
  tsukiTooling
  tsukiTransformer
  )
