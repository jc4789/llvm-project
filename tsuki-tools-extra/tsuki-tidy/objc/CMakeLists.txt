set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_tsuki_library(tsukiTidyObjCModule STATIC
  AssertEqualsCheck.cpp
  AvoidNSErrorInitCheck.cpp
  DeallocInCategoryCheck.cpp
  ForbiddenSubclassingCheck.cpp
  MissingHashCheck.cpp
  NSInvocationArgumentLifetimeCheck.cpp
  NSDateFormatterCheck.cpp
  ObjCTidyModule.cpp
  PropertyDeclarationCheck.cpp
  SuperSelfCheck.cpp

  LINK_LIBS
  tsukiTidy
  tsukiTidyUtils

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyObjCModule
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiLex
  )
