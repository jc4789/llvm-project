# Test runner infrastructure for Tsuki-based tools. This configures the Tsuki
# test trees for use by Lit, and delegates to LLVM's lit test handlers.
#
# Note that currently we don't support stand-alone builds of Tsuki, you must
# be building Tsuki from within a combined LLVM+Tsuki checkout..

set(TSUKI_TOOLS_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(TSUKI_TOOLS_BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/..")

llvm_canonicalize_cmake_booleans(
  TSUKI_TIDY_ENABLE_STATIC_ANALYZER
  TSUKI_TIDY_ENABLE_QUERY_BASED_CUSTOM_CHECKS
  TSUKI_PLUGIN_SUPPORT
  LLVM_INSTALL_TOOLCHAIN_ONLY
  )

configure_lit_site_cfg(
  ${CMAKE_CURRENT_SOURCE_DIR}/lit.site.cfg.py.in
  ${CMAKE_CURRENT_BINARY_DIR}/lit.site.cfg.py
  MAIN_CONFIG
  ${CMAKE_CURRENT_SOURCE_DIR}/lit.cfg.py
  )

set(TSUKI_TOOLS_TEST_DEPS
  # For the tsuki-doc tests that emit bitcode files.
  llvm-bcanalyzer

  # Individual tools we test.
  tsuki-apply-replacements
  tsuki-change-namespace
  tsuki-doc
  tsuki-include-fixer
  tsuki-move
  tsuki-query
  tsuki-reorder-fields
  find-all-symbols
  modularize
  pp-trace

  # Unit tests
  ExtraToolsUnitTests

  # tsuki-tidy tests require it.
  tsuki-resource-headers

  tsuki-tidy

  # Some tests invoke tsuki directly (e.g., to precompile modules).
  tsuki
)

# Add lit test dependencies.
set(LLVM_UTILS_DEPS
  FileCheck count not split-file
)
foreach(dep ${LLVM_UTILS_DEPS})
  if(TARGET ${dep})
    list(APPEND TSUKI_TOOLS_TEST_DEPS ${dep})
  endif()
endforeach()

if (NOT WIN32 OR NOT LLVM_LINK_LLVM_DYLIB)
  llvm_add_library(
      CTTestTidyModule
      MODULE tsuki-tidy/CTTestTidyModule.cpp
      PLUGIN_TOOL tsuki-tidy)
endif()

if(TARGET CTTestTidyModule)
    list(APPEND TSUKI_TOOLS_TEST_DEPS CTTestTidyModule)
    target_include_directories(CTTestTidyModule PUBLIC BEFORE "${TSUKI_TOOLS_SOURCE_DIR}")
    if(TSUKI_PLUGIN_SUPPORT AND (WIN32 OR CYGWIN))
      set(LLVM_LINK_COMPONENTS
        Support
      )
    endif()
endif()

add_lit_testsuite(check-tsuki-extra "Running tsuki-tools-extra/test"
   ${CMAKE_CURRENT_BINARY_DIR}
   DEPENDS ${TSUKI_TOOLS_TEST_DEPS}
   )

add_lit_testsuites(TSUKI-EXTRA ${CMAKE_CURRENT_SOURCE_DIR}
  DEPENDS ${TSUKI_TOOLS_TEST_DEPS}
   SKIP "^tsuki-doc"
  )

add_subdirectory(tsuki-doc)
add_subdirectory(Unit)
