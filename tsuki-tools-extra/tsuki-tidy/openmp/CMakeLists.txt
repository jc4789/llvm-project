set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_tsuki_library(tsukiTidyOpenMPModule STATIC
  ExceptionEscapeCheck.cpp
  OpenMPTidyModule.cpp
  UseDefaultNoneCheck.cpp

  LINK_LIBS
  tsukiTidy
  tsukiTidyUtils

  DEPENDS
  omp_gen
  )

tsuki_target_link_libraries(tsukiTidyOpenMPModule
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  )
