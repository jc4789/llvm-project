set(LLVM_SUBPROJECT_TITLE "Tsuki Tools Extra")

include(CMakeDependentOption)
include(GNUInstallDirs)

option(TSUKI_TIDY_ENABLE_STATIC_ANALYZER
  "Include static analyzer checks in tsuki-tidy" ON)
option(TSUKI_TIDY_ENABLE_QUERY_BASED_CUSTOM_CHECKS
  "Enable query-based custom checks in tsuki-tidy" ON)

if(TSUKI_INCLUDE_TESTS)
  umbrella_lit_testsuite_begin(check-tsuki-tools)

  option(TSUKI_TOOLS_TEST_USE_VG "Run Tsuki tools' tests under Valgrind" OFF)
  if(TSUKI_TOOLS_TEST_USE_VG)
    set_property(GLOBAL APPEND PROPERTY LLVM_TSUKI_TOOLS_LIT_EXTRA_ARGS "--vg")
  endif()
endif()

add_subdirectory(tsuki-apply-replacements)
add_subdirectory(tsuki-reorder-fields)
add_subdirectory(modularize)
add_subdirectory(tsuki-tidy)

add_subdirectory(tsuki-change-namespace)
add_subdirectory(tsuki-doc)
add_subdirectory(tsuki-include-fixer)
add_subdirectory(tsuki-move)
add_subdirectory(tsuki-query)
add_subdirectory(include-cleaner)
add_subdirectory(pp-trace)
add_subdirectory(tool-template)

option(TSUKI_TOOLS_EXTRA_INCLUDE_DOCS "Generate build targets for the Tsuki Extra Tools docs."
  ${LLVM_INCLUDE_DOCS})
if( TSUKI_TOOLS_EXTRA_INCLUDE_DOCS )
  add_subdirectory(docs)
endif()

# tsukid has its own CMake tree. It requires threads.
CMAKE_DEPENDENT_OPTION(TSUKI_ENABLE_TSUKID "Build tsukid language server" ON
                       "LLVM_ENABLE_THREADS" OFF)
if (TSUKI_ENABLE_TSUKID)
  add_subdirectory(tsukid)
endif()

# Add the common testsuite after all the tools.
if(TSUKI_INCLUDE_TESTS)
  add_subdirectory(test)
  add_subdirectory(unittests)
  umbrella_lit_testsuite_end(check-tsuki-tools)
endif()
