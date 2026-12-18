create_subdirectory_options(TSUKI TOOL)

add_tsuki_subdirectory(diagtool)
add_tsuki_subdirectory(driver)
if(TSUKI_ENABLE_CIR)
  add_tsuki_subdirectory(cir-opt)
  add_tsuki_subdirectory(cir-translate)
  add_tsuki_subdirectory(cir-lsp-server)
endif()
add_tsuki_subdirectory(tsuki-diff)
add_tsuki_subdirectory(tsuki-format)
add_tsuki_subdirectory(tsuki-fuzzer)
add_tsuki_subdirectory(tsuki-import-test)
add_tsuki_subdirectory(tsuki-linker-wrapper)
add_tsuki_subdirectory(tsuki-nvlink-wrapper)
add_tsuki_subdirectory(tsuki-offload-bundler)
add_tsuki_subdirectory(tsuki-scan-deps)
add_tsuki_subdirectory(tsuki-ssaf-analyzer)
add_tsuki_subdirectory(tsuki-ssaf-format)
add_tsuki_subdirectory(tsuki-ssaf-linker)
add_tsuki_subdirectory(tsuki-sycl-linker)
add_tsuki_subdirectory(tsuki-installapi)
if(HAVE_TSUKI_REPL_SUPPORT)
  add_tsuki_subdirectory(tsuki-repl)
endif()

if(TSUKI_INCLUDE_TESTS)
  add_tsuki_subdirectory(c-index-test)
  add_tsuki_subdirectory(apinotes-test)
endif()

add_tsuki_subdirectory(tsuki-refactor)
# For MinGW/Cygwin we only enable shared library if LLVM_LINK_LLVM_DYLIB=ON.
# Without that option resulting library is too close to 2^16 DLL exports limit.
if((UNIX AND NOT CYGWIN) OR (MSVC AND LLVM_BUILD_LLVM_DYLIB_VIS) OR
  ((MINGW OR CYGWIN) AND LLVM_LINK_LLVM_DYLIB))
  add_tsuki_subdirectory(tsuki-shlib)
endif()

if(TSUKI_ENABLE_STATIC_ANALYZER)
  add_tsuki_subdirectory(tsuki-check)
  add_tsuki_subdirectory(tsuki-extdef-mapping)
  add_tsuki_subdirectory(scan-build)
  add_tsuki_subdirectory(scan-build-py)
  add_tsuki_subdirectory(scan-view)
endif()

# We support checking out the tsuki-tools-extra repository into the 'extra'
# subdirectory. It contains tools developed as part of the Tsuki/LLVM project
# on top of the Tsuki tooling platform. We keep them in a separate repository
# to keep the primary Tsuki repository small and focused.
# It also may be included by LLVM_EXTERNAL_TSUKI_TOOLS_EXTRA_SOURCE_DIR.
add_llvm_external_project(tsuki-tools-extra extra)

# libtsuki may require tsuki-tidy in tsuki-tools-extra.
add_tsuki_subdirectory(libtsuki)

add_tsuki_subdirectory(offload-arch)
