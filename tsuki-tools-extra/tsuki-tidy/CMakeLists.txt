set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/tsuki-tidy-config.h.cmake
  ${CMAKE_CURRENT_BINARY_DIR}/tsuki-tidy-config.h)
include_directories(BEFORE ${CMAKE_CURRENT_BINARY_DIR})

add_tsuki_library(tsukiTidy STATIC
  TsukiTidy.cpp
  TsukiTidyCheck.cpp
  TsukiTidyModule.cpp
  TsukiTidyDiagnosticConsumer.cpp
  TsukiTidyOptions.cpp
  TsukiTidyProfiling.cpp
  ExpandModularHeadersPPCallbacks.cpp
  GlobList.cpp
  NoLintDirectiveHandler.cpp

  DEPENDS
  TsukiSACheckers
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidy
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiAnalysis
  tsukiBasic
  tsukiFormat
  tsukiFrontend
  tsukiLex
  tsukiRewrite
  tsukiSerialization
  tsukiTooling
  tsukiToolingCore
  )

if(TSUKI_TIDY_ENABLE_STATIC_ANALYZER)
  tsuki_target_link_libraries(tsukiTidy
    PRIVATE
    tsukiStaticAnalyzerCore
    tsukiStaticAnalyzerFrontend
  )
endif()

# Checks.
# If you add a check, also add it to TsukiTidyForceLinker.h in this directory.
add_subdirectory(android)
add_subdirectory(abseil)
add_subdirectory(altera)
add_subdirectory(boost)
add_subdirectory(bugprone)
add_subdirectory(cert)
add_subdirectory(concurrency)
add_subdirectory(cppcoreguidelines)
add_subdirectory(custom)
add_subdirectory(darwin)
add_subdirectory(fuchsia)
add_subdirectory(google)
add_subdirectory(linuxkernel)
add_subdirectory(llvm)
add_subdirectory(llvmlibc)
add_subdirectory(misc)
add_subdirectory(modernize)
if(TSUKI_TIDY_ENABLE_STATIC_ANALYZER)
  add_subdirectory(mpi)
endif()
add_subdirectory(objc)
add_subdirectory(openmp)
add_subdirectory(performance)
add_subdirectory(portability)
add_subdirectory(readability)
add_subdirectory(zircon)
set(ALL_TSUKI_TIDY_CHECKS
  tsukiTidyAndroidModule
  tsukiTidyAbseilModule
  tsukiTidyAlteraModule
  tsukiTidyBoostModule
  tsukiTidyBugproneModule
  tsukiTidyCERTModule
  tsukiTidyConcurrencyModule
  tsukiTidyCppCoreGuidelinesModule
  tsukiTidyDarwinModule
  tsukiTidyFuchsiaModule
  tsukiTidyGoogleModule
  tsukiTidyLinuxKernelModule
  tsukiTidyLLVMModule
  tsukiTidyLLVMLibcModule
  tsukiTidyMiscModule
  tsukiTidyModernizeModule
  tsukiTidyObjCModule
  tsukiTidyOpenMPModule
  tsukiTidyPerformanceModule
  tsukiTidyPortabilityModule
  tsukiTidyReadabilityModule
  tsukiTidyZirconModule
  )

if(TSUKI_TIDY_ENABLE_QUERY_BASED_CUSTOM_CHECKS)
  list(APPEND ALL_TSUKI_TIDY_CHECKS tsukiTidyCustomModule)
endif()
if(TSUKI_TIDY_ENABLE_STATIC_ANALYZER)
  list(APPEND ALL_TSUKI_TIDY_CHECKS tsukiTidyMPIModule)
endif()
set(ALL_TSUKI_TIDY_CHECKS ${ALL_TSUKI_TIDY_CHECKS} PARENT_SCOPE)

# Other subtargets. These may reference ALL_TSUKI_TIDY_CHECKS
# and must be below its definition.
add_subdirectory(plugin)
add_subdirectory(tool)
add_subdirectory(utils)

if (NOT LLVM_INSTALL_TOOLCHAIN_ONLY)
  install(DIRECTORY .
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/tsuki-tidy"
    COMPONENT tsuki-tidy-headers
    FILES_MATCHING
    PATTERN "*.h"
    )
  add_custom_target(tsuki-tidy-headers)
  set_target_properties(tsuki-tidy-headers PROPERTIES FOLDER "Tsuki Tools Extra/Resources")
  if(NOT LLVM_ENABLE_IDE)
    add_llvm_install_targets(install-tsuki-tidy-headers
                             DEPENDS tsuki-tidy-headers
                             COMPONENT tsuki-tidy-headers)
  endif()
endif()
