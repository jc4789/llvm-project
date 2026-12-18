include(GNUInstallPackageDir)
include(ExtendPath)
include(LLVMDistributionSupport)
include(FindPrefixFromConfig)

# Generate a list of CMake library targets so that other CMake projects can
# link against them. LLVM calls its version of this file LLVMExports.cmake, but
# the usual CMake convention seems to be ${Project}Targets.cmake.
set(TSUKI_INSTALL_PACKAGE_DIR "${CMAKE_INSTALL_PACKAGEDIR}/tsuki" CACHE STRING
  "Path for CMake subdirectory for Tsuki (defaults to '${CMAKE_INSTALL_PACKAGEDIR}/tsuki')")

# Keep this in sync with llvm/cmake/CMakeLists.txt!
set(LLVM_INSTALL_PACKAGE_DIR "${CMAKE_INSTALL_PACKAGEDIR}/llvm" CACHE STRING
  "Path for CMake subdirectory for LLVM (defaults to '${CMAKE_INSTALL_PACKAGEDIR}/llvm')")
# CMAKE_INSTALL_PACKAGEDIR might be absolute, so don't reuse below.
string(REPLACE "${CMAKE_CFG_INTDIR}" "." llvm_builddir "${LLVM_LIBRARY_DIR}")
set(llvm_cmake_builddir "${llvm_builddir}/cmake/llvm")
if(TSUKI_BUILT_STANDALONE)
  # CMAKE_INSTALL_PACKAGEDIR might be absolute, so don't reuse below.
  set(tsuki_cmake_builddir "${CMAKE_BINARY_DIR}/lib${LLVM_LIBDIR_SUFFIX}/cmake/tsuki")
else()
  set(tsuki_cmake_builddir "${llvm_builddir}/cmake/tsuki")
endif()

get_property(TSUKI_EXPORTS GLOBAL PROPERTY TSUKI_EXPORTS)
export(TARGETS ${TSUKI_EXPORTS} FILE ${tsuki_cmake_builddir}/TsukiTargets.cmake)

# Generate TsukiConfig.cmake for the build tree.
set(TSUKI_CONFIG_CMAKE_DIR "${tsuki_cmake_builddir}")
set(TSUKI_CONFIG_LLVM_CMAKE_DIR "${llvm_cmake_builddir}")
set(TSUKI_CONFIG_INCLUDE_EXPORTS "include(\"${tsuki_cmake_builddir}/TsukiTargets.cmake\")")
set(TSUKI_CONFIG_INCLUDE_DIRS
  "${TSUKI_SOURCE_DIR}/include"
  "${TSUKI_BINARY_DIR}/include"
  )
configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/TsukiConfig.cmake.in
  ${tsuki_cmake_builddir}/TsukiConfig.cmake
  @ONLY)
configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/TsukiConfigVersion.cmake.in
  ${tsuki_cmake_builddir}/TsukiConfigVersion.cmake
  @ONLY)
set(TSUKI_CONFIG_CMAKE_DIR)
set(TSUKI_CONFIG_LLVM_CMAKE_DIR)

# For compatibility with projects that include(TsukiConfig)
# via CMAKE_MODULE_PATH, place API modules next to it.
# Copy without source permissions because the source could be read-only,
# but we need to write into the copied folder.
file(COPY .
  DESTINATION ${tsuki_cmake_builddir}
  NO_SOURCE_PERMISSIONS
  FILES_MATCHING PATTERN *.cmake
  PATTERN CMakeFiles EXCLUDE
  )

# Generate TsukiConfig.cmake for the install tree.
find_prefix_from_config(TSUKI_CONFIG_CODE TSUKI_INSTALL_PREFIX "${TSUKI_INSTALL_PACKAGE_DIR}")
extend_path(TSUKI_CONFIG_CMAKE_DIR "\${TSUKI_INSTALL_PREFIX}" "${TSUKI_INSTALL_PACKAGE_DIR}")
extend_path(TSUKI_CONFIG_LLVM_CMAKE_DIR "\${TSUKI_INSTALL_PREFIX}" "${LLVM_INSTALL_PACKAGE_DIR}")
get_config_exports_includes(Tsuki TSUKI_CONFIG_INCLUDE_EXPORTS)
extend_path(base_includedir "\${TSUKI_INSTALL_PREFIX}" "${CMAKE_INSTALL_INCLUDEDIR}")
set(TSUKI_CONFIG_INCLUDE_DIRS
  "${base_includedir}"
  )
configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/TsukiConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/TsukiConfig.cmake
  @ONLY)
configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/TsukiConfigVersion.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/TsukiConfigVersion.cmake
  @ONLY)
set(TSUKI_CONFIG_CODE)
set(TSUKI_CONFIG_CMAKE_DIR)

if (NOT LLVM_INSTALL_TOOLCHAIN_ONLY)
  install_distribution_exports(Tsuki)

  install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/TsukiConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/TsukiConfigVersion.cmake
    ${CMAKE_CURRENT_SOURCE_DIR}/AddTsuki.cmake
    DESTINATION ${TSUKI_INSTALL_PACKAGE_DIR}
    COMPONENT tsuki-cmake-exports)

  if(NOT LLVM_ENABLE_IDE)
    # Add a dummy target so this can be used with LLVM_DISTRIBUTION_COMPONENTS
    add_custom_target(tsuki-cmake-exports)
    add_llvm_install_targets(install-tsuki-cmake-exports
                             COMPONENT tsuki-cmake-exports)
  endif()
endif()
