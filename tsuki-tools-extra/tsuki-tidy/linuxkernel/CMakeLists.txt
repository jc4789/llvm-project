set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_tsuki_library(tsukiTidyLinuxKernelModule STATIC
  LinuxKernelTidyModule.cpp
  MustCheckErrsCheck.cpp

  LINK_LIBS
  tsukiTidy
  tsukiTidyUtils

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyLinuxKernelModule
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiLex
  )
