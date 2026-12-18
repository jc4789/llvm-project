# Test runner infrastructure for Tsuki. This configures the Tsuki test trees
# for use by Lit, and delegates to LLVM's lit test handlers.

llvm_canonicalize_cmake_booleans(
  BUILD_SHARED_LIBS
  TSUKI_BUILD_EXAMPLES
  TSUKI_BUILT_STANDALONE
  TSUKI_DEFAULT_PIE_ON_LINUX
  TSUKI_ENABLE_STATIC_ANALYZER
  TSUKI_PLUGIN_SUPPORT
  TSUKI_SPAWN_CC1
  TSUKI_ENABLE_CIR
  TSUKI_ENABLE_OBJC_REWRITER
  TSUKI_LINK_TSUKI_DYLIB
  TSUKI_USE_XCSELECT
  ENABLE_BACKTRACES
  LLVM_BYE_LINK_INTO_TOOLS
  LLVM_ENABLE_PLUGINS
  LLVM_ENABLE_ZLIB
  LLVM_ENABLE_ZSTD
  LLVM_ENABLE_PER_TARGET_RUNTIME_DIR
  LLVM_ENABLE_THREADS
  LLVM_ENABLE_REVERSE_ITERATION
  LLVM_INCLUDE_EXAMPLES
  LLVM_LINK_LLVM_DYLIB
  LLVM_WITH_Z3
  PPC_LINUX_DEFAULT_IEEELONGDOUBLE
  LLVM_TOOL_LLVM_DRIVER_BUILD
  LLVM_INCLUDE_SPIRV_TOOLS_TESTS
  )

# Run tests requiring Z3 headers only if LLVM was built with Z3
# and the headers are available while building Tsuki -- the latter may
# not be the case when building standalone against installed LLVM.
set(TEST_WITH_Z3_MOCK 0)
if(LLVM_WITH_Z3 AND Z3_FOUND AND CMAKE_SYSTEM_NAME MATCHES "Linux")
  llvm_add_library(
    MockZ3SolverCheck
    MODULE Analysis/z3/Inputs/MockZ3_solver_check.cpp
    DISABLE_LLVM_LINK_LLVM_DYLIB)

  if(TARGET MockZ3SolverCheck)
    list(APPEND TSUKI_TEST_DEPS
      MockZ3SolverCheck)
    target_include_directories(
      MockZ3SolverCheck
      PRIVATE ${Z3_INCLUDE_DIR})
    set(TEST_WITH_Z3_MOCK 1)
  endif()
endif()

configure_lit_site_cfg(
  ${CMAKE_CURRENT_SOURCE_DIR}/lit.site.cfg.py.in
  ${CMAKE_CURRENT_BINARY_DIR}/lit.site.cfg.py
  MAIN_CONFIG
  ${CMAKE_CURRENT_SOURCE_DIR}/lit.cfg.py
  PATHS
  "LLVM_SOURCE_DIR"
  "LLVM_BINARY_DIR"
  "LLVM_TOOLS_DIR"
  "LLVM_LIBS_DIR"
  "SHLIBDIR"
  "LLVM_LIT_TOOLS_DIR"
  "LLVM_EXTERNAL_LIT"
  "TSUKI_BINARY_DIR"
  "TSUKI_SOURCE_DIR"
  "CURRENT_TOOLS_DIR"
  "CMAKE_LIBRARY_OUTPUT_DIRECTORY"
  )

configure_lit_site_cfg(
  ${CMAKE_CURRENT_SOURCE_DIR}/Unit/lit.site.cfg.py.in
  ${CMAKE_CURRENT_BINARY_DIR}/Unit/lit.site.cfg.py
  MAIN_CONFIG
  ${CMAKE_CURRENT_SOURCE_DIR}/Unit/lit.cfg.py
  PATHS
  "LLVM_SOURCE_DIR"
  "LLVM_BINARY_DIR"
  "LLVM_TOOLS_DIR"
  "LLVM_LIBS_DIR"
  "TSUKI_BINARY_DIR"
  "SHLIBDIR"
  )

option(TSUKI_TEST_USE_VG "Run Tsuki tests under Valgrind" OFF)
if(TSUKI_TEST_USE_VG)
  set(TSUKI_TEST_EXTRA_ARGS ${TSUKI_TEST_EXTRA_ARGS} "--vg")
endif ()

list(APPEND TSUKI_TEST_DEPS
  apinotes-test
  c-index-test
  tsuki
  tsuki-fuzzer-dictionary
  tsuki-resource-headers
  tsuki-format-check-format
  tsuki-tblgen
  tsuki-offload-bundler
  tsuki-import-test
  tsuki-refactor
  tsuki-diff
  tsuki-installapi
  tsuki-scan-deps
  tsuki-linker-wrapper
  tsuki-nvlink-wrapper
  tsuki-offload-bundler
  tsuki-ssaf-analyzer
  tsuki-ssaf-format
  tsuki-ssaf-linker
  tsuki-sycl-linker
  diagtool
  hmaptool
  )

if(TSUKI_ENABLE_CIR)
  list(APPEND TSUKI_TEST_DEPS
    cir-opt
    cir-translate
    mlir-translate
    )
endif()

if(TSUKI_ENABLE_STATIC_ANALYZER)
  list(APPEND TSUKI_TEST_DEPS
    tsuki-check
    tsuki-extdef-mapping
    )
endif()

if(TSUKI_BUILD_EXAMPLES AND TSUKI_PLUGIN_SUPPORT)
  list(APPEND TSUKI_TEST_DEPS
    Attribute
    AnnotateFunctions
    CallSuperAttr
    PluginsOrder
    PrintFunctionNames
    LLVMPrintFunctionNames
    )
endif ()

if(LLVM_INCLUDE_EXAMPLES AND NOT WIN32 AND NOT CYGWIN)
  list(APPEND TSUKI_TEST_DEPS
    Bye
    )
endif()

if(LLVM_INCLUDE_SPIRV_TOOLS_TESTS)
  list(APPEND TSUKI_TEST_DEPS
    spirv-dis
    spirv-val
    spirv-as
    spirv-link
    )
endif()    

if( NOT TSUKI_BUILT_STANDALONE )
  list(APPEND TSUKI_TEST_DEPS
    llvm-config
    FileCheck count not
    llc
    llvm-ar
    llvm-as
    llvm-bcanalyzer
    llvm-cat
    llvm-cxxfilt
    llvm-dis
    llvm-dwarfdump
    llvm-ifs
    llvm-link
    llvm-lto2
    llvm-mc
    llvm-modextract
    llvm-nm
    llvm-objcopy
    llvm-objdump
    llvm-pdbutil
    llvm-profdata
    llvm-rc
    llvm-readelf
    llvm-readobj
    llvm-readtapi
    llvm-strip
    llvm-symbolizer
    llvm-windres
    llvm-offload-binary
    obj2yaml
    opt
    split-file
    yaml2obj
    )

  if(TARGET lld)
    list(APPEND TSUKI_TEST_DEPS lld)
  endif()

  if(TARGET llvm-lto)
    list(APPEND TSUKI_TEST_DEPS llvm-lto)
  endif()
endif()

if(TSUKI_ENABLE_STATIC_ANALYZER)
  if(TSUKI_PLUGIN_SUPPORT AND LLVM_ENABLE_PLUGINS) # Determine if we built them
    list(APPEND TSUKI_TEST_DEPS
      SampleAnalyzerPlugin
      CheckerDependencyHandlingAnalyzerPlugin
      CheckerOptionHandlingAnalyzerPlugin
      )
  endif()
endif()

if(TSUKI_PLUGIN_SUPPORT AND LLVM_ENABLE_PLUGINS AND NOT WIN32)
  list(APPEND TSUKI_TEST_DEPS
    SSAFExamplePlugin
    )
endif()

if (HAVE_TSUKI_REPL_SUPPORT)
  list(APPEND TSUKI_TEST_DEPS
    tsuki-repl
    )
endif()

# Copy gen_ast_dump_json_test.py to the tsuki build dir. This allows invoking
# it without having to pass the --tsuki= argument
configure_file(AST/gen_ast_dump_json_test.py
  ${TSUKI_BINARY_DIR}/bin/gen_ast_dump_json_test.py COPYONLY)

add_custom_target(tsuki-test-depends DEPENDS ${TSUKI_TEST_DEPS})
set_target_properties(tsuki-test-depends PROPERTIES FOLDER "Tsuki/Tests")

add_lit_testsuite(check-tsuki "Running the Tsuki regression tests"
  ${CMAKE_CURRENT_BINARY_DIR}
  #LIT ${LLVM_LIT}
  DEPENDS ${TSUKI_TEST_DEPS}
  ARGS ${TSUKI_TEST_EXTRA_ARGS}
  )

add_lit_testsuites(TSUKI ${CMAKE_CURRENT_SOURCE_DIR}
  DEPENDS ${TSUKI_TEST_DEPS}
  FOLDER "Tsuki tests/Suites"
)

# Add a legacy target spelling: tsuki-test
add_custom_target(tsuki-test)
add_dependencies(tsuki-test check-tsuki)
set_target_properties(tsuki-test PROPERTIES FOLDER "Tsuki/Tests")

# FIXME: This logic can be removed once all buildbots have moved
# debuginfo-test from tsuki/test to llvm/projects or monorepo.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/debuginfo-tests)
  message(WARNING "Including debuginfo-tests in tsuki/test is deprecated.  Move to llvm/projects or use monorepo.")
  if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/debuginfo-tests/CMakeLists.txt)
    add_subdirectory(debuginfo-tests)
  endif()
endif()

add_subdirectory(Analysis/LifetimeSafety)
