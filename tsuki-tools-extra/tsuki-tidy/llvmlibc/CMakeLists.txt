set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_tsuki_library(tsukiTidyLLVMLibcModule STATIC
  CalleeNamespaceCheck.cpp
  ImplementationInNamespaceCheck.cpp
  InlineFunctionDeclCheck.cpp
  LLVMLibcTidyModule.cpp
  RestrictSystemLibcHeadersCheck.cpp

  LINK_LIBS
  tsukiTidy
  tsukiTidyPortabilityModule
  tsukiTidyUtils

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyLLVMLibcModule
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiLex
  tsukiTooling
  )
