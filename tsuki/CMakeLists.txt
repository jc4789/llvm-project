cmake_minimum_required(VERSION 3.20.0)
if("${CMAKE_VERSION}" VERSION_LESS "3.31.0")
  message(WARNING
    "Your CMake version is ${CMAKE_VERSION}. Starting with LLVM 24, the "
    "minimum version of CMake required to build LLVM will become 3.31.0, and "
    "using an older CMake will become an error. Please upgrade your CMake to "
    "at least 3.31.0 now to avoid issues in the future.")
endif()

set(LLVM_SUBPROJECT_TITLE "Tsuki")

if(NOT DEFINED LLVM_COMMON_CMAKE_UTILS)
  set(LLVM_COMMON_CMAKE_UTILS ${CMAKE_CURRENT_SOURCE_DIR}/../cmake)
endif()
include(${LLVM_COMMON_CMAKE_UTILS}/Modules/CMakePolicy.cmake
  NO_POLICY_SCOPE)

# If we are not building as a part of LLVM, build Tsuki as an
# standalone project, using LLVM as an external library:
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(Tsuki)
  set(TSUKI_BUILT_STANDALONE TRUE)
endif()

# Make sure that our source directory is on the current cmake module path so that
# we can include cmake files from this directory.
list(INSERT CMAKE_MODULE_PATH 0
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/modules"
  "${LLVM_COMMON_CMAKE_UTILS}/Modules"
  )

# Must go below project(..)
include(GNUInstallDirs)
include(GetDarwinLinkerVersion)

if(TSUKI_BUILT_STANDALONE)
  set(CMAKE_CXX_STANDARD 17 CACHE STRING "C++ standard to conform to")
  set(CMAKE_CXX_STANDARD_REQUIRED YES)
  set(CMAKE_CXX_EXTENSIONS NO)

  if(NOT MSVC_IDE)
    set(LLVM_ENABLE_ASSERTIONS ${ENABLE_ASSERTIONS}
      CACHE BOOL "Enable assertions")
    # Assertions should follow llvm-config's.
    mark_as_advanced(LLVM_ENABLE_ASSERTIONS)
  endif()

  find_package(LLVM REQUIRED HINTS "${LLVM_CMAKE_DIR}")
  list(APPEND CMAKE_MODULE_PATH "${LLVM_DIR}")

  # Turn into CACHE PATHs for overwritting
  set(LLVM_INCLUDE_DIRS ${LLVM_INCLUDE_DIRS} CACHE PATH "Path to llvm/include and any other header dirs needed")
  set(LLVM_BINARY_DIR "${LLVM_BINARY_DIR}" CACHE PATH "Path to LLVM build tree")
  set(LLVM_MAIN_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../llvm" CACHE PATH "Path to LLVM source tree")
  set(LLVM_TOOLS_BINARY_DIR "${LLVM_TOOLS_BINARY_DIR}" CACHE PATH "Path to llvm/bin")
  set(LLVM_LIBRARY_DIR "${LLVM_LIBRARY_DIR}" CACHE PATH "Path to llvm/lib")

  find_program(LLVM_TABLEGEN_EXE "llvm-tblgen" ${LLVM_TOOLS_BINARY_DIR}
    NO_DEFAULT_PATH)

  # They are used as destination of target generators.
  set(LLVM_RUNTIME_OUTPUT_INTDIR ${CMAKE_BINARY_DIR}/${CMAKE_CFG_INTDIR}/bin)
  set(LLVM_LIBRARY_OUTPUT_INTDIR ${CMAKE_BINARY_DIR}/${CMAKE_CFG_INTDIR}/lib${LLVM_LIBDIR_SUFFIX})
  if(WIN32 OR CYGWIN)
    # DLL platform -- put DLLs into bin.
    set(LLVM_SHLIB_OUTPUT_INTDIR ${LLVM_RUNTIME_OUTPUT_INTDIR})
  else()
    set(LLVM_SHLIB_OUTPUT_INTDIR ${LLVM_LIBRARY_OUTPUT_INTDIR})
  endif()

  option(LLVM_INSTALL_TOOLCHAIN_ONLY
    "Only include toolchain files in the 'install' target." OFF)

  option(LLVM_FORCE_USE_OLD_TOOLCHAIN
    "Set to ON to force using an old, unsupported host toolchain." OFF)
  option(TSUKI_ENABLE_BOOTSTRAP "Generate the tsuki bootstrap target" OFF)
  option(LLVM_ENABLE_LIBXML2 "Use libxml2 if available." ON)

  separate_arguments(LLVM_DEFINITIONS_LIST NATIVE_COMMAND ${LLVM_DEFINITIONS})
  add_definitions(${LLVM_DEFINITIONS_LIST})
  list(APPEND CMAKE_REQUIRED_DEFINITIONS ${LLVM_DEFINITIONS_LIST})

  include(AddLLVM)
  include(TableGen)
  include(HandleLLVMOptions)
  include(VersionFromVCS)
  include(CheckAtomic)
  include(GetErrcMessages)
  include(LLVMDistributionSupport)

  if(CMAKE_CROSSCOMPILING)
    set(LLVM_USE_HOST_TOOLS ON)
    include(CrossCompile)
    llvm_create_cross_target(Tsuki NATIVE "" Release)
  endif()

  set(PACKAGE_VERSION "${LLVM_PACKAGE_VERSION}")
  set(BUG_REPORT_URL "${LLVM_PACKAGE_BUGREPORT}" CACHE STRING
    "Default URL where bug reports are to be submitted.")

  if (NOT DEFINED LLVM_INCLUDE_TESTS)
    set(LLVM_INCLUDE_TESTS ON)
  endif()

  include_directories(${LLVM_INCLUDE_DIRS})
  link_directories("${LLVM_LIBRARY_DIR}")

  set( CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin )
  set( CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib${LLVM_LIBDIR_SUFFIX} )
  set( CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib${LLVM_LIBDIR_SUFFIX} )

  find_package(Python3 ${LLVM_MINIMUM_PYTHON_VERSION} REQUIRED
    COMPONENTS Interpreter)

  if(LLVM_INCLUDE_TESTS)
    # Check prebuilt llvm/utils.
    if(EXISTS ${LLVM_TOOLS_BINARY_DIR}/FileCheck${CMAKE_EXECUTABLE_SUFFIX}
        AND EXISTS ${LLVM_TOOLS_BINARY_DIR}/count${CMAKE_EXECUTABLE_SUFFIX}
        AND EXISTS ${LLVM_TOOLS_BINARY_DIR}/not${CMAKE_EXECUTABLE_SUFFIX})
      set(LLVM_UTILS_PROVIDED ON)
    endif()

    # Seek installed Lit.
    find_program(LLVM_LIT
                 NAMES llvm-lit lit.py lit
                 PATHS "${LLVM_MAIN_SRC_DIR}/utils/lit"
                 DOC "Path to lit.py")

    if(EXISTS ${LLVM_MAIN_SRC_DIR}/utils/lit/lit.py)
      # Note: path not really used, except for checking if lit was found
      if(EXISTS ${LLVM_MAIN_SRC_DIR}/utils/llvm-lit)
        add_subdirectory(${LLVM_MAIN_SRC_DIR}/utils/llvm-lit utils/llvm-lit)
      endif()
      if(NOT LLVM_UTILS_PROVIDED)
        add_subdirectory(${LLVM_MAIN_SRC_DIR}/utils/FileCheck utils/FileCheck)
        add_subdirectory(${LLVM_MAIN_SRC_DIR}/utils/count utils/count)
        add_subdirectory(${LLVM_MAIN_SRC_DIR}/utils/not utils/not)
        set(LLVM_UTILS_PROVIDED ON)
        set(TSUKI_TEST_DEPS FileCheck count not)
      endif()
    endif()

    if (NOT TARGET llvm_gtest)
        message(FATAL_ERROR "llvm-gtest not found. Please install llvm-gtest or disable tests with -DLLVM_INCLUDE_TESTS=OFF")
    endif()

    if(LLVM_LIT)
      # Define the default arguments to use with 'lit', and an option for the user
      # to override.
      set(LIT_ARGS_DEFAULT "-sv")
      if (MSVC OR XCODE)
        set(LIT_ARGS_DEFAULT "${LIT_ARGS_DEFAULT} --no-progress-bar")
      endif()
      set(LLVM_LIT_ARGS "${LIT_ARGS_DEFAULT}" CACHE STRING "Default options for lit")

      get_errc_messages(LLVM_LIT_ERRC_MESSAGES)

      # On Win32 hosts, provide an option to specify the path to the GnuWin32 tools.
      if( WIN32 AND NOT CYGWIN )
        set(LLVM_LIT_TOOLS_DIR "" CACHE PATH "Path to GnuWin32 tools")
      endif()
    else()
      set(LLVM_INCLUDE_TESTS OFF)
    endif()

    umbrella_lit_testsuite_begin(check-all)

    # If LLVM was built with Z3, check if we still have the headers around.
    # They are used by a few tests.
    if (LLVM_WITH_Z3)
      find_package(Z3 4.8.9)
    endif()
  endif() # LLVM_INCLUDE_TESTS
endif() # standalone

# This allows disabling tsuki's XML dependency even if LLVM finds libxml2.
# By default, tsuki depends on libxml2 if LLVM does.
option(TSUKI_ENABLE_LIBXML2 "Whether libtsuki may depend on libxml2"
       ${LLVM_ENABLE_LIBXML2})

if(TSUKI_ENABLE_LIBXML2)
  # Don't look for libxml if we're using MSan, since uninstrumented third party
  # code may call MSan interceptors like strlen, leading to false positives.
  if(NOT LLVM_USE_SANITIZER MATCHES "Memory.*")
    set (LIBXML2_FOUND 0)
    find_package(LibXml2 2.5.3 QUIET)
    if (LIBXML2_FOUND)
      set(TSUKI_HAVE_LIBXML 1)
    endif()
  endif()
endif()

if(TSUKI_ENABLE_CIR)
  if (TSUKI_BUILT_STANDALONE)
    message(FATAL_ERROR
      "TsukiIR is not yet supported in the standalone build.")
  endif()
  if (NOT "${LLVM_ENABLE_PROJECTS}" MATCHES "MLIR|mlir")
    message(FATAL_ERROR
      "Cannot build TsukiIR without MLIR in LLVM_ENABLE_PROJECTS")
  endif()
endif()

include(CheckIncludeFile)
check_include_file(sys/resource.h TSUKI_HAVE_RLIMITS)

# This check requires _GNU_SOURCE on linux
check_include_file(dlfcn.h TSUKI_HAVE_DLFCN_H)
if( TSUKI_HAVE_DLFCN_H )
  include(CMakePushCheckState)
  include(CheckLibraryExists)
  include(CheckSymbolExists)
  check_library_exists(dl dlopen "" HAVE_LIBDL)
  cmake_push_check_state()
  if( HAVE_LIBDL )
    list(APPEND CMAKE_REQUIRED_LIBRARIES dl)
  endif()
  list(APPEND CMAKE_REQUIRED_DEFINITIONS -D_GNU_SOURCE)
  check_symbol_exists(dladdr dlfcn.h TSUKI_HAVE_DLADDR)
  cmake_pop_check_state()
endif()

set(TSUKI_RESOURCE_DIR "" CACHE STRING
  "Relative directory from the Tsuki binary to its resource files.")

set(C_INCLUDE_DIRS "" CACHE STRING
  "Colon separated list of directories tsuki will search for headers.")

set(USE_DEPRECATED_GCC_INSTALL_PREFIX OFF CACHE BOOL "Temporary workaround before GCC_INSTALL_PREFIX is completely removed")
set(GCC_INSTALL_PREFIX "" CACHE PATH "Directory where gcc is installed." )
set(DEFAULT_SYSROOT "" CACHE STRING
  "Default <path> to all compiler invocations for --sysroot=<path>." )
if(GCC_INSTALL_PREFIX AND NOT USE_DEPRECATED_GCC_INSTALL_PREFIX)
  message(FATAL_ERROR "GCC_INSTALL_PREFIX is deprecated and will be removed. Use "
    "configuration files (https://tsuki.llvm.org/docs/UsersManual.html#configuration-files)"
    "to specify the default --gcc-install-dir= or --gcc-triple=. --gcc-toolchain= is discouraged. "
    "See https://github.com/llvm/llvm-project/pull/77537 for detail.")
endif()

cmake_dependent_option(TSUKI_USE_XCSELECT "Use libxcselect to find the macOS SDK." OFF "APPLE" OFF)

if(TSUKI_USE_XCSELECT)
  if(DEFAULT_SYSROOT)
    message(FATAL_ERROR "Setting DEFAULT_SYSROOT is incompatible with TSUKI_USE_XCSELECT.")
  endif()

  check_include_file(xcselect.h TSUKI_HAVE_XCSELECT_H)
  if(NOT TSUKI_HAVE_XCSELECT_H)
    message(FATAL_ERROR "TSUKI_USE_XCSELECT is enabled but xcselect.h was not found.")
  endif()

  include(CheckSymbolExists)
  list(APPEND CMAKE_REQUIRED_LIBRARIES xcselect)
  check_symbol_exists(xcselect_host_sdk_path xcselect.h TSUKI_HAVE_XCSELECT_HOST_SDK_PATH)
  list(REMOVE_ITEM CMAKE_REQUIRED_LIBRARIES xcselect)

  if(NOT TSUKI_HAVE_XCSELECT_HOST_SDK_PATH)
    message(FATAL_ERROR "TSUKI_USE_XCSELECT is enabled but either libxcselect is not available "
      "or it is missing xcselect_host_sdk_path.")
  endif()

  set(XCSELECT_VALID_POLICIES LATEST MATCHING_ONLY MATCHING_PREFERRED)
  set(TSUKI_XCSELECT_HOST_SDK_POLICY "LATEST" CACHE STRING
    "Policy to use for xcselect. One of: ${XCSELECT_VALID_POLICIES}")
  set_property(CACHE TSUKI_XCSELECT_HOST_SDK_POLICY PROPERTY STRINGS ${XCSELECT_VALID_POLICIES})
  string(TOUPPER ${TSUKI_XCSELECT_HOST_SDK_POLICY} TSUKI_XCSELECT_HOST_SDK_POLICY)
  list(JOIN XCSELECT_VALID_POLICIES "|" XCSELECT_POLICY_REGEX)

  if(NOT TSUKI_XCSELECT_HOST_SDK_POLICY MATCHES "^XCSELECT_HOST_SDK_POLICY_(${XCSELECT_POLICY_REGEX})$")
    if(NOT TSUKI_XCSELECT_HOST_SDK_POLICY IN_LIST XCSELECT_VALID_POLICIES)
      message(FATAL_ERROR
        "TSUKI_XCSELECT_HOST_SDK_POLICY (${TSUKI_XCSELECT_HOST_SDK_POLICY}) must be one of: ${XCSELECT_VALID_POLICIES}")
    endif()
    set(TSUKI_XCSELECT_HOST_SDK_POLICY "XCSELECT_HOST_SDK_POLICY_${TSUKI_XCSELECT_HOST_SDK_POLICY}")
  endif()
endif()

set(ENABLE_LINKER_BUILD_ID OFF CACHE BOOL "pass --build-id to ld")

set(ENABLE_X86_RELAX_RELOCATIONS ON CACHE BOOL
    "enable x86 relax relocations by default")

set(PPC_LINUX_DEFAULT_IEEELONGDOUBLE OFF CACHE BOOL
    "Enable IEEE binary128 as default long double format on PowerPC Linux.")

set(TSUKI_SPAWN_CC1 OFF CACHE BOOL
    "Whether tsuki should use a new process for the CC1 invocation")

option(TSUKI_DEFAULT_PIE_ON_LINUX "Default to -fPIE and -pie on linux-gnu" ON)

set(TSUKI_DEFAULT_LINKER "" CACHE STRING
  "Default linker to use (linker name or absolute path, empty for platform default)")

set(TSUKI_DEFAULT_CXX_STDLIB "" CACHE STRING
  "Default C++ stdlib to use (\"libstdc++\" or \"libc++\", empty for platform default")
if (NOT(TSUKI_DEFAULT_CXX_STDLIB STREQUAL "" OR
        TSUKI_DEFAULT_CXX_STDLIB STREQUAL "libstdc++" OR
        TSUKI_DEFAULT_CXX_STDLIB STREQUAL "libc++"))
  message(WARNING "Resetting default C++ stdlib to use platform default")
  set(TSUKI_DEFAULT_CXX_STDLIB "" CACHE STRING
    "Default C++ stdlib to use (\"libstdc++\" or \"libc++\", empty for platform default" FORCE)
endif()

set(TSUKI_DEFAULT_RTLIB "" CACHE STRING
  "Default runtime library to use (\"libgcc\" or \"compiler-rt\", empty for platform default)")
if (NOT(TSUKI_DEFAULT_RTLIB STREQUAL "" OR
        TSUKI_DEFAULT_RTLIB STREQUAL "libgcc" OR
        TSUKI_DEFAULT_RTLIB STREQUAL "compiler-rt"))
  message(WARNING "Resetting default rtlib to use platform default")
  set(TSUKI_DEFAULT_RTLIB "" CACHE STRING
    "Default runtime library to use (\"libgcc\" or \"compiler-rt\", empty for platform default)" FORCE)
endif()

set(TSUKI_DEFAULT_UNWINDLIB "" CACHE STRING
  "Default unwind library to use (\"none\" \"libgcc\" or \"libunwind\", empty to match runtime library.)")
if (TSUKI_DEFAULT_UNWINDLIB STREQUAL "")
  if (TSUKI_DEFAULT_RTLIB STREQUAL "libgcc")
    set (TSUKI_DEFAULT_UNWINDLIB "libgcc" CACHE STRING "" FORCE)
  endif()
endif()

if (NOT(TSUKI_DEFAULT_UNWINDLIB STREQUAL "" OR
        TSUKI_DEFAULT_UNWINDLIB STREQUAL "none" OR
        TSUKI_DEFAULT_UNWINDLIB STREQUAL "libgcc" OR
        TSUKI_DEFAULT_UNWINDLIB STREQUAL "libunwind"))
  message(WARNING "Resetting default unwindlib to use platform default")
  set(TSUKI_DEFAULT_UNWINDLIB "" CACHE STRING
    "Default unwind library to use (\"none\" \"libgcc\" or \"libunwind\", empty to match runtime library.)" FORCE)
endif()

set(TSUKI_DEFAULT_OBJCOPY "objcopy" CACHE STRING
  "Default objcopy executable to use.")

set(TSUKI_DEFAULT_OPENMP_RUNTIME "libomp" CACHE STRING
  "Default OpenMP runtime used by -fopenmp.")

set(TSUKI_SYSTEMZ_DEFAULT_ARCH "z10" CACHE STRING "SystemZ Default Arch")

set(TSUKI_VENDOR ${PACKAGE_VENDOR} CACHE STRING
  "Vendor-specific text for showing with version information.")

set(TSUKI_REPOSITORY_STRING "" CACHE STRING
  "Vendor-specific text for showing the repository the source is taken from.")

if(TSUKI_REPOSITORY_STRING)
  add_definitions(-DTSUKI_REPOSITORY_STRING="${TSUKI_REPOSITORY_STRING}")
endif()

set(TSUKI_VENDOR_UTI "org.llvm.tsuki" CACHE STRING
  "Vendor-specific uti.")

set(TSUKI_PYTHON_BINDINGS_VERSIONS "" CACHE STRING
    "Python versions to install libtsuki python bindings for")

set(TSUKI_LINK_TSUKI_DYLIB ${LLVM_LINK_LLVM_DYLIB} CACHE BOOL
    "Link tools against libtsuki-cpp.so")

if (NOT LLVM_LINK_LLVM_DYLIB AND TSUKI_LINK_TSUKI_DYLIB)
  message(FATAL_ERROR "Cannot set TSUKI_LINK_TSUKI_DYLIB=ON when "
                      "LLVM_LINK_LLVM_DYLIB=OFF")
endif()

# The libdir suffix must exactly match whatever LLVM's configuration used.
set(TSUKI_LIBDIR_SUFFIX "${LLVM_LIBDIR_SUFFIX}")

set(TSUKI_TOOLS_INSTALL_DIR "${CMAKE_INSTALL_BINDIR}" CACHE PATH
    "Path for binary subdirectory (defaults to '${CMAKE_INSTALL_BINDIR}')")
mark_as_advanced(TSUKI_TOOLS_INSTALL_DIR)

set(TSUKI_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR})
set(TSUKI_BINARY_DIR ${CMAKE_CURRENT_BINARY_DIR})

if( CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR AND NOT MSVC_IDE )
  message(FATAL_ERROR "In-source builds are not allowed. "
"Please create a directory and run cmake "
"from there, passing the path to this source directory as the last argument. "
"This process created the file `CMakeCache.txt' and the directory "
"`CMakeFiles'. Please delete them.")
endif()

# If TSUKI_VERSION_* is specified, use it, if not use LLVM_VERSION_*.
if(NOT DEFINED TSUKI_VERSION_MAJOR)
  set(TSUKI_VERSION_MAJOR ${LLVM_VERSION_MAJOR})
endif()
if(NOT DEFINED TSUKI_VERSION_MINOR)
  set(TSUKI_VERSION_MINOR ${LLVM_VERSION_MINOR})
endif()
if(NOT DEFINED TSUKI_VERSION_PATCHLEVEL)
  set(TSUKI_VERSION_PATCHLEVEL ${LLVM_VERSION_PATCH})
endif()
if(NOT DEFINED TSUKI_VERSION_SUFFIX)
  set(TSUKI_VERSION_SUFFIX ${LLVM_VERSION_SUFFIX})
endif()
set(TSUKI_VERSION "${TSUKI_VERSION_MAJOR}.${TSUKI_VERSION_MINOR}.${TSUKI_VERSION_PATCHLEVEL}${TSUKI_VERSION_SUFFIX}")
set(MAX_TSUKI_ABI_COMPAT_VERSION "${LLVM_VERSION_MAJOR}")
message(STATUS "Tsuki version: ${TSUKI_VERSION}")

# Configure the Version.inc file.
configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/include/tsuki/Basic/Version.inc.in
  ${CMAKE_CURRENT_BINARY_DIR}/include/tsuki/Basic/Version.inc)

# Add appropriate flags for GCC
if (LLVM_COMPILER_IS_GCC_COMPATIBLE)
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fno-common -Woverloaded-virtual")

  # Enable -pedantic for Tsuki even if it's not enabled for LLVM.
  if (NOT LLVM_ENABLE_PEDANTIC)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -pedantic -Wno-long-long")
  endif ()

  if (CMAKE_CXX_COMPILER_ID MATCHES "Tsuki")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wno-nested-anon-types" )
  endif ()
endif ()

# Determine HOST_LINK_VERSION on Darwin.
set(HOST_LINK_VERSION "" CACHE STRING "Host linker version on Darwin")
if (APPLE AND NOT HOST_LINK_VERSION AND NOT CMAKE_LINKER MATCHES ".*lld.*")
  get_darwin_linker_version(HOST_LINK_VERSION)
  set(HOST_LINK_VERSION "${HOST_LINK_VERSION}" CACHE STRING "Host linker version on Darwin" FORCE)
endif()
if (HOST_LINK_VERSION)
  message(STATUS "Host linker version: ${HOST_LINK_VERSION}")
endif()

include(AddTsuki)

set(CMAKE_INCLUDE_CURRENT_DIR ON)

include_directories(BEFORE
  ${CMAKE_CURRENT_BINARY_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  )

if (NOT LLVM_INSTALL_TOOLCHAIN_ONLY)
  install(DIRECTORY include/tsuki include/tsuki-c
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    COMPONENT tsuki-headers
    FILES_MATCHING
    PATTERN "*.def"
    PATTERN "*.h"
    PATTERN "config.h" EXCLUDE
    )

  install(DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/include/tsuki
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    COMPONENT tsuki-headers
    FILES_MATCHING
    PATTERN "CMakeFiles" EXCLUDE
    PATTERN "*.inc"
    PATTERN "*.h"
    )

  # Installing the headers needs to depend on generating any public
  # tablegen'd headers.
  add_custom_target(tsuki-headers DEPENDS tsuki-tablegen-targets)
  set_target_properties(tsuki-headers PROPERTIES FOLDER "Tsuki/Resources")
  if(NOT LLVM_ENABLE_IDE)
    add_llvm_install_targets(install-tsuki-headers
                             DEPENDS tsuki-headers
                             COMPONENT tsuki-headers)
  endif()

  add_custom_target(bash-autocomplete DEPENDS utils/bash-autocomplete.sh)
  set_target_properties(bash-autocomplete PROPERTIES FOLDER "Tsuki/Misc")
  install(FILES utils/bash-autocomplete.sh
          DESTINATION "${CMAKE_INSTALL_DATADIR}/tsuki"
          COMPONENT bash-autocomplete)
  if(NOT LLVM_ENABLE_IDE)
    add_llvm_install_targets(install-bash-autocomplete
                             DEPENDS bash-autocomplete
                             COMPONENT bash-autocomplete)
  endif()
endif()

option(TSUKI_BUILD_TOOLS
  "Build the Tsuki tools. If OFF, just generate build targets." ON)

if(LLVM_ENABLE_PLUGINS OR LLVM_EXPORT_SYMBOLS_FOR_PLUGINS)
  set(HAVE_TSUKI_PLUGIN_SUPPORT ON)
else()
  set(HAVE_TSUKI_PLUGIN_SUPPORT OFF)
endif()
CMAKE_DEPENDENT_OPTION(TSUKI_PLUGIN_SUPPORT
  "Build tsuki with plugin support" ON
  "HAVE_TSUKI_PLUGIN_SUPPORT" OFF)

# If libstdc++ is statically linked, tsuki-repl needs to statically link libstdc++
# itself, which is not possible in many platforms because of current limitations in
# JIT stack. (more platforms need to be supported by JITLink)
if(NOT LLVM_STATIC_LINK_CXX_STDLIB)
  set(HAVE_TSUKI_REPL_SUPPORT ON)
endif()

option(TSUKI_ENABLE_OBJC_REWRITER "Build the Objective-C rewriter tool" OFF)

option(TSUKI_ENABLE_STATIC_ANALYZER
  "Include static analyzer in tsuki binary." ON)

option(TSUKI_ENABLE_PROTO_FUZZER "Build Tsuki protobuf fuzzer." OFF)

option(TSUKI_USE_EXPERIMENTAL_CONST_INTERP
  "Use the new experimental constant interpreter for compile-time evaluation." OFF)

if (DEFINED TSUKI_ENABLE_ARCMT)
  set(TSUKI_ENABLE_OBJC_REWRITER ${TSUKI_ENABLE_ARCMT})
  message(DEPRECATION "'TSUKI_ENABLE_ARCMT' is deprecated as ARCMigrate has been removed from Tsuki. Please use 'TSUKI_ENABLE_OBJC_REWRITER' instead to enable or disable the Objective-C rewriter.")
endif()

# This option is a stop-gap, we should commit to removing this as
# soon as possible. See discussion:
# https://discourse.llvm.org/t/rationale-for-removing-versioned-libtsuki-middle-ground-to-keep-it-behind-option/
option(TSUKI_FORCE_MATCHING_LIBTSUKI_SOVERSION
  "Force the SOVERSION of libtsuki to be equal to TSUKI_MAJOR" ON)

# Tsuki version information
set(TSUKI_EXECUTABLE_VERSION
    "${TSUKI_VERSION_MAJOR}" CACHE STRING
    "Major version number that will be appended to the tsuki executable name")
set(LIBTSUKI_LIBRARY_VERSION
    "${TSUKI_VERSION_MAJOR}" CACHE STRING
    "Major version number that will be appended to the libtsuki library")
mark_as_advanced(TSUKI_EXECUTABLE_VERSION LIBTSUKI_LIBRARY_VERSION)

option(TSUKI_INCLUDE_TESTS
       "Generate build targets for the Tsuki unit tests."
       ${LLVM_INCLUDE_TESTS})

option(TSUKI_ENABLE_HLSL "Include HLSL build products" Off)
# While HLSL support is experimental this should stay hidden.
mark_as_advanced(TSUKI_ENABLE_HLSL)

add_subdirectory(utils/TableGen)

# Export TSUKI_TABLEGEN_EXE for use by flang docs.
set(TSUKI_TABLEGEN_EXE "${TSUKI_TABLEGEN_EXE}" CACHE INTERNAL "")

add_subdirectory(include)

# All targets below may depend on all tablegen'd files.
get_property(TSUKI_TABLEGEN_TARGETS GLOBAL PROPERTY TSUKI_TABLEGEN_TARGETS)
add_custom_target(tsuki-tablegen-targets
  DEPENDS
  omp_gen
  TsukiDriverOptions
  ${TSUKI_TABLEGEN_TARGETS})
set_target_properties(tsuki-tablegen-targets PROPERTIES FOLDER "Tsuki/Tablegenning/Targets")
list(APPEND LLVM_COMMON_DEPENDS tsuki-tablegen-targets)

# Force target to be built as soon as possible. Tsuki modules builds depend
# header-wise on it as they ship all headers from the umbrella folders. Building
# an entire module might include header, which depends on intrinsics_gen.
if(LLVM_ENABLE_MODULES)
  list(APPEND LLVM_COMMON_DEPENDS intrinsics_gen)
endif()

add_subdirectory(lib)
add_subdirectory(tools)
add_subdirectory(runtime)

option(TSUKI_BUILD_EXAMPLES "Build TSUKI example programs by default." OFF)
option(TSUKI_INCLUDE_EXAMPLES
       "Generate build targets for the Tsuki examples."
       ${LLVM_INCLUDE_EXAMPLES})
if (TSUKI_INCLUDE_EXAMPLES)
  add_subdirectory(examples)
endif()

if(APPLE)
  # this line is needed as a cleanup to ensure that any CMakeCaches with the old
  # default value get updated to the new default.
  if(TSUKI_ORDER_FILE STREQUAL "")
    unset(TSUKI_ORDER_FILE CACHE)
    unset(TSUKI_ORDER_FILE)
  endif()


  set(TSUKI_ORDER_FILE ${CMAKE_CURRENT_BINARY_DIR}/tsuki.order CACHE FILEPATH
    "Order file to use when compiling tsuki in order to improve startup time (Darwin Only - requires ld64).")

  if(NOT EXISTS ${TSUKI_ORDER_FILE})
    string(FIND "${TSUKI_ORDER_FILE}" "${CMAKE_CURRENT_BINARY_DIR}" PATH_START)
    if(PATH_START EQUAL 0)
      file(WRITE ${TSUKI_ORDER_FILE} "\n")
    else()
      message(FATAL_ERROR "Specified order file '${TSUKI_ORDER_FILE}' does not exist.")
    endif()
  endif()
endif()


if( TSUKI_INCLUDE_TESTS )
  find_package(Perl)

  add_subdirectory(unittests)
  list(APPEND TSUKI_TEST_DEPS TsukiUnitTests)
  list(APPEND TSUKI_TEST_PARAMS
    tsuki_unit_site_config=${CMAKE_CURRENT_BINARY_DIR}/test/Unit/lit.site.cfg
  )
  add_subdirectory(test)
  add_subdirectory(bindings/python/tests)

  if(TSUKI_BUILT_STANDALONE)
    umbrella_lit_testsuite_end(check-all)
  endif()
endif()

add_subdirectory(utils/perf-training)

option(TSUKI_INCLUDE_DOCS "Generate build targets for the Tsuki docs."
  ${LLVM_INCLUDE_DOCS})
if( TSUKI_INCLUDE_DOCS )
  add_subdirectory(docs)
endif()

# Custom target to install all tsuki libraries.
add_custom_target(tsuki-libraries)
set_target_properties(tsuki-libraries PROPERTIES FOLDER "Tsuki/Install")

if(NOT LLVM_ENABLE_IDE)
  add_llvm_install_targets(install-tsuki-libraries
                           DEPENDS tsuki-libraries
                           COMPONENT tsuki-libraries)
endif()

get_property(TSUKI_LIBS GLOBAL PROPERTY TSUKI_LIBS)
if(TSUKI_LIBS)
  list(REMOVE_DUPLICATES TSUKI_LIBS)
  foreach(lib ${TSUKI_LIBS})
    add_dependencies(tsuki-libraries ${lib})
    if(NOT LLVM_ENABLE_IDE)
      add_dependencies(install-tsuki-libraries install-${lib})
      add_dependencies(install-tsuki-libraries-stripped install-${lib}-stripped)
    endif()
  endforeach()
endif()

add_subdirectory(cmake/modules)

if(TSUKI_STAGE)
  message(STATUS "Setting current tsuki stage to: ${TSUKI_STAGE}")
endif()

if (TSUKI_ENABLE_BOOTSTRAP)
  include(ExternalProject)

  add_custom_target(tsuki-bootstrap-deps DEPENDS tsuki)

  if(NOT TSUKI_STAGE)
    set(TSUKI_STAGE stage1)
  endif()

  string(REGEX MATCH "stage([0-9]*)" MATCHED_STAGE "${TSUKI_STAGE}")
  if(MATCHED_STAGE)
    if(NOT LLVM_BUILD_INSTRUMENTED)
      math(EXPR STAGE_NUM "${CMAKE_MATCH_1} + 1")
      set(NEXT_TSUKI_STAGE stage${STAGE_NUM})
    else()
      set(NEXT_TSUKI_STAGE stage${CMAKE_MATCH_1})
    endif()
  else()
    set(NEXT_TSUKI_STAGE bootstrap)
  endif()

  if(BOOTSTRAP_LLVM_BUILD_INSTRUMENTED)
    set(NEXT_TSUKI_STAGE ${NEXT_TSUKI_STAGE}-instrumented)
  endif()
  message(STATUS "Setting next tsuki stage to: ${NEXT_TSUKI_STAGE}")


  set(STAMP_DIR ${CMAKE_CURRENT_BINARY_DIR}/${NEXT_TSUKI_STAGE}-stamps/)
  set(BINARY_DIR ${CMAKE_CURRENT_BINARY_DIR}/${NEXT_TSUKI_STAGE}-bins/)

  if(BOOTSTRAP_LLVM_ENABLE_LLD)
    # adding lld to tsuki-bootstrap-deps without having it enabled in
    # LLVM_ENABLE_PROJECTS just generates a cryptic error message.
    if (NOT "lld" IN_LIST LLVM_ENABLE_PROJECTS)
      message(FATAL_ERROR "LLD is enabled in the bootstrap build, but lld is not in LLVM_ENABLE_PROJECTS")
    endif()
    add_dependencies(tsuki-bootstrap-deps lld)
  endif()

  if (WIN32)
    # Build llvm-rc and llvm-mt which are needed by the Windows build.
    add_dependencies(tsuki-bootstrap-deps llvm-rc)
    if(LLVM_ENABLE_LIBXML2)
      add_dependencies(tsuki-bootstrap-deps llvm-mt)
    endif()
  endif()

  # If the next stage is LTO we need to depend on LTO and possibly lld or LLVMgold
  if(BOOTSTRAP_LLVM_ENABLE_LTO OR LLVM_ENABLE_LTO AND NOT LLVM_BUILD_INSTRUMENTED)
    if(APPLE)
      add_dependencies(tsuki-bootstrap-deps LTO)
      # on Darwin we need to set DARWIN_LTO_LIBRARY so that -flto will work
      # using the just-built compiler, and we need to override DYLD_LIBRARY_PATH
      # so that the host object file tools will use the just-built libLTO.
      # However if System Integrity Protection is enabled the DYLD variables
      # will be scrubbed from the environment of any base system commands. This
      # includes /bin/sh, which ninja uses when executing build commands. To
      # work around the envar being filtered away we pass it in as a CMake
      # variable, and have LLVM's CMake append the envar to the archiver calls.
      set(LTO_LIBRARY -DDARWIN_LTO_LIBRARY=${LLVM_SHLIB_OUTPUT_INTDIR}/libLTO.dylib
        -DDYLD_LIBRARY_PATH=${LLVM_LIBRARY_OUTPUT_INTDIR})
      set(${TSUKI_STAGE}_LIBTOOL -DCMAKE_LIBTOOL=${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-libtool-darwin)
    elseif(MSVC)
      add_dependencies(tsuki-bootstrap-deps llvm-lib)
      set(${TSUKI_STAGE}_AR -DCMAKE_AR=${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-lib)
    elseif(NOT WIN32)
      add_dependencies(tsuki-bootstrap-deps llvm-ar llvm-ranlib)
      if(NOT BOOTSTRAP_LLVM_ENABLE_LLD AND LLVM_BINUTILS_INCDIR)
        add_dependencies(tsuki-bootstrap-deps LLVMgold)
      endif()
      set(${TSUKI_STAGE}_AR -DCMAKE_AR=${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-ar)
      set(${TSUKI_STAGE}_RANLIB -DCMAKE_RANLIB=${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-ranlib)
    endif()
  endif()

  if(TSUKI_BOOTSTRAP_EXTRA_DEPS)
    add_dependencies(tsuki-bootstrap-deps ${TSUKI_BOOTSTRAP_EXTRA_DEPS})
  endif()

  add_custom_target(${NEXT_TSUKI_STAGE}-clear
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/${NEXT_TSUKI_STAGE}-cleared
    )
  add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${NEXT_TSUKI_STAGE}-cleared
    DEPENDS tsuki-bootstrap-deps
    COMMAND ${CMAKE_COMMAND} -E remove_directory ${BINARY_DIR}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${BINARY_DIR}
    COMMAND ${CMAKE_COMMAND} -E remove_directory ${STAMP_DIR}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${STAMP_DIR}
    COMMENT "Clobberring ${NEXT_TSUKI_STAGE} build and stamp directories"
    )

  if(CMAKE_VERBOSE_MAKEFILE)
    set(verbose -DCMAKE_VERBOSE_MAKEFILE=On)
  endif()

  set(_BOOTSTRAP_DEFAULT_PASSTHROUGH
    PACKAGE_VERSION
    PACKAGE_VENDOR
    LLVM_VERSION_MAJOR
    LLVM_VERSION_MINOR
    LLVM_VERSION_PATCH
    LLVM_VERSIONED_DYLIB_NAME_ON_DARWIN
    LLVM_UNVERSIONED_LIBTSUKI_ON_DARWIN
    LLVM_UNVERSIONED_LIBLTO_ON_DARWIN
    TSUKI_VERSION_MAJOR
    TSUKI_VERSION_MINOR
    TSUKI_VERSION_PATCHLEVEL
    TSUKI_VERSION_SUFFIX
    TSUKI_VENDOR
    LLVM_VERSION_SUFFIX
    LLVM_BINUTILS_INCDIR
    TSUKI_REPOSITORY_STRING
    CMAKE_MAKE_PROGRAM
    CMAKE_OSX_ARCHITECTURES
    CMAKE_BUILD_TYPE
    LLVM_ENABLE_PROJECTS
    LLVM_ENABLE_RUNTIMES)

  # We don't need to depend on compiler-rt/libcxx if we're building instrumented
  # because the next stage will use the same compiler used to build this stage.
  if(NOT LLVM_BUILD_INSTRUMENTED)
    if(TARGET compiler-rt)
      add_dependencies(tsuki-bootstrap-deps compiler-rt)
    endif()
    if(TARGET cxx-headers)
      add_dependencies(tsuki-bootstrap-deps cxx-headers)
    endif()
  endif()

  set(C_COMPILER "tsuki")
  set(CXX_COMPILER "tsuki++")
  if(WIN32)
    set(C_COMPILER "tsuki-cl.exe")
    set(CXX_COMPILER "tsuki-cl.exe")
  endif()

  set(COMPILER_OPTIONS
    -DCMAKE_CXX_COMPILER=${LLVM_RUNTIME_OUTPUT_INTDIR}/${CXX_COMPILER}
    -DCMAKE_C_COMPILER=${LLVM_RUNTIME_OUTPUT_INTDIR}/${C_COMPILER}
    -DCMAKE_ASM_COMPILER=${LLVM_RUNTIME_OUTPUT_INTDIR}/${C_COMPILER}
    -DCMAKE_ASM_COMPILER_ID=Tsuki)

  # cmake requires CMAKE_LINKER to be specified if the compiler is MSVC-like,
  # otherwise it defaults the linker to be link.exe.
  if(BOOTSTRAP_LLVM_ENABLE_LLD)
    if((WIN32 AND NOT BOOTSTRAP_CMAKE_SYSTEM_NAME) OR BOOTSTRAP_CMAKE_SYSTEM_NAME STREQUAL "Windows")
      set(${TSUKI_STAGE}_LINKER -DCMAKE_LINKER=${LLVM_RUNTIME_OUTPUT_INTDIR}/lld-link${CMAKE_EXECUTABLE_SUFFIX})
    endif()
  endif()

  if(BOOTSTRAP_CMAKE_SYSTEM_NAME)
    set(${TSUKI_STAGE}_TABLEGEN
      -DLLVM_TABLEGEN=${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-tblgen
      -DTSUKI_TABLEGEN=${LLVM_RUNTIME_OUTPUT_INTDIR}/tsuki-tblgen)
    if(BOOTSTRAP_CMAKE_SYSTEM_NAME STREQUAL "Linux")
      if(BOOTSTRAP_LLVM_ENABLE_LLD)
        set(${TSUKI_STAGE}_LINKER -DCMAKE_LINKER=${LLVM_RUNTIME_OUTPUT_INTDIR}/ld.lld)
      endif()
      if(NOT BOOTSTRAP_LLVM_ENABLE_LTO)
        add_dependencies(tsuki-bootstrap-deps llvm-ar llvm-ranlib)
        set(${TSUKI_STAGE}_AR -DCMAKE_AR=${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-ar)
        set(${TSUKI_STAGE}_RANLIB -DCMAKE_RANLIB=${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-ranlib)
      endif()
      add_dependencies(tsuki-bootstrap-deps llvm-objcopy llvm-strip)
      set(${TSUKI_STAGE}_OBJCOPY -DCMAKE_OBJCOPY=${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-objcopy)
      set(${TSUKI_STAGE}_STRIP -DCMAKE_STRIP=${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-strip)
      set(${TSUKI_STAGE}_READELF -DCMAKE_READELF=${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-readelf)
    endif()
  endif()

  if(BOOTSTRAP_LLVM_BUILD_INSTRUMENTED)
    add_dependencies(tsuki-bootstrap-deps llvm-profdata)
    set(PGO_OPT -DLLVM_PROFDATA=${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-profdata)
    string(TOUPPER "${BOOTSTRAP_LLVM_BUILD_INSTRUMENTED}" BOOTSTRAP_LLVM_BUILD_INSTRUMENTED)
    if (BOOTSTRAP_LLVM_BUILD_INSTRUMENTED STREQUAL "CSSPGO")
      add_dependencies(tsuki-bootstrap-deps llvm-profgen)
      list(APPEND PGO_OPT -DLLVM_PROFGEN=${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-profgen)
    endif()
  endif()

  if(LLVM_BUILD_INSTRUMENTED)
    string(TOUPPER "${LLVM_BUILD_INSTRUMENTED}" LLVM_BUILD_INSTRUMENTED)
    if (LLVM_BUILD_INSTRUMENTED STREQUAL "CSSPGO")
      set(PGO_OPT_SPROFDATA "${CMAKE_CURRENT_BINARY_DIR}/utils/perf-training/tsuki.sprofdata" CACHE STRING "")
      set(PGO_OPT_SPROFDATA_PROVIDER generate-sprofdata CACHE STRING "")
      add_dependencies(tsuki-bootstrap-deps ${PGO_OPT_SPROFDATA_PROVIDER})
      set(PGO_OPT -DLLVM_SPROFDATA_FILE=${PGO_OPT_SPROFDATA})
    else()
      set(PGO_OPT_PROFDATA "${CMAKE_CURRENT_BINARY_DIR}/utils/perf-training/tsuki.profdata" CACHE STRING "")
      set(PGO_OPT_PROFDATA_PROVIDER generate-profdata CACHE STRING "")
      add_dependencies(tsuki-bootstrap-deps ${PGO_OPT_PROFDATA_PROVIDER})
      set(PGO_OPT -DLLVM_PROFDATA_FILE=${PGO_OPT_PROFDATA})
    endif()
    # Use the current tools for LTO instead of the instrumented ones
    list(APPEND _BOOTSTRAP_DEFAULT_PASSTHROUGH
      CMAKE_CXX_COMPILER
      CMAKE_C_COMPILER
      CMAKE_ASM_COMPILER
      CMAKE_AR
      CMAKE_RANLIB
      DARWIN_LTO_LIBRARY
      DYLD_LIBRARY_PATH)

    set(COMPILER_OPTIONS)
    set(LTO_LIBRARY)
    set(LTO_AR)
    set(LTO_RANLIB)
  endif()

  # Populate the passthrough variables
  foreach(variableName ${TSUKI_BOOTSTRAP_PASSTHROUGH} ${_BOOTSTRAP_DEFAULT_PASSTHROUGH})
    if(DEFINED ${variableName})
      if("${${variableName}}" STREQUAL "")
        set(value "")
      else()
        string(REPLACE ";" "|" value "${${variableName}}")
      endif()
      list(APPEND PASSTHROUGH_VARIABLES
        -D${variableName}=${value})
    endif()
  endforeach()

  # Find all variables that start with BOOTSTRAP_ and populate a variable with
  # them.
  get_cmake_property(variableNames VARIABLES)
  foreach(variableName ${variableNames})
    if(variableName MATCHES "^BOOTSTRAP_")
      string(SUBSTRING ${variableName} 10 -1 varName)
      string(REPLACE ";" "|" value "${${variableName}}")
      list(APPEND PASSTHROUGH_VARIABLES
        -D${varName}=${value})
    endif()
    if(${variableName} AND variableName MATCHES "LLVM_EXTERNAL_.*_SOURCE_DIR")
      list(APPEND PASSTHROUGH_VARIABLES
        -D${variableName}=${${variableName}})
    endif()
  endforeach()

  # Build arguments for native tool used in CMake.
  set(build_configuration "$<CONFIG>")
  set(build_tool_args "${LLVM_EXTERNAL_PROJECT_BUILD_TOOL_ARGS}")
  if(NOT build_tool_args STREQUAL "")
    string(PREPEND build_tool_args "-- ")
    separate_arguments(build_tool_args UNIX_COMMAND "${build_tool_args}")
  endif()

  ExternalProject_Add(${NEXT_TSUKI_STAGE}
    DEPENDS tsuki-bootstrap-deps
    PREFIX ${NEXT_TSUKI_STAGE}
    SOURCE_DIR ${CMAKE_SOURCE_DIR}
    STAMP_DIR ${STAMP_DIR}
    BINARY_DIR ${BINARY_DIR}
    EXCLUDE_FROM_ALL 1
    CMAKE_ARGS
                # We shouldn't need to set this here, but INSTALL_DIR doesn't
                # seem to work, so instead I'm passing this through
                -DCMAKE_INSTALL_PREFIX=${CMAKE_INSTALL_PREFIX}
                ${PASSTHROUGH_VARIABLES}
                ${TSUKI_BOOTSTRAP_CMAKE_ARGS}
                 -DTSUKI_STAGE=${NEXT_TSUKI_STAGE}
                ${COMPILER_OPTIONS}
                ${${TSUKI_STAGE}_TABLEGEN}
                ${LTO_LIBRARY} ${verbose} ${PGO_OPT}
                ${${TSUKI_STAGE}_LINKER}
                ${${TSUKI_STAGE}_AR}
                ${${TSUKI_STAGE}_RANLIB}
                ${${TSUKI_STAGE}_OBJCOPY}
                ${${TSUKI_STAGE}_STRIP}
                ${${TSUKI_STAGE}_LIBTOOL}
    BUILD_COMMAND ${CMAKE_COMMAND} --build ${BINARY_DIR}
                                   --config ${build_configuration}
                                   ${build_tool_args}
    INSTALL_COMMAND ""
    STEP_TARGETS configure build
    USES_TERMINAL_CONFIGURE 1
    USES_TERMINAL_BUILD 1
    USES_TERMINAL_INSTALL 1
    LIST_SEPARATOR |
    )

  # exclude really-install from main target
  set_target_properties(${NEXT_TSUKI_STAGE} PROPERTIES _EP_really-install_EXCLUDE_FROM_MAIN On)
  ExternalProject_Add_Step(${NEXT_TSUKI_STAGE} really-install
    COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --target install
    COMMENT "Performing install step for '${NEXT_TSUKI_STAGE}'"
    DEPENDEES build
    USES_TERMINAL 1
  )
  ExternalProject_Add_StepTargets(${NEXT_TSUKI_STAGE} really-install)
  add_custom_target(${NEXT_TSUKI_STAGE}-install DEPENDS ${NEXT_TSUKI_STAGE}-really-install)

  if(NOT TSUKI_BOOTSTRAP_TARGETS)
    set(TSUKI_BOOTSTRAP_TARGETS check-llvm check-tsuki check-all)
  endif()
  foreach(target ${TSUKI_BOOTSTRAP_TARGETS})

    ExternalProject_Add_Step(${NEXT_TSUKI_STAGE} ${target}
      COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --target ${target}
      COMMENT "Performing ${target} for '${NEXT_TSUKI_STAGE}'"
      DEPENDEES configure
      # We need to set ALWAYS to ON here, otherwise these targets won't be
      # built on a second invocation of ninja.  The targets have their own
      # logic to determine if they should build or not so setting ALWAYS ON
      # here does not mean the targets will always rebuild it just means that
      # they will check their dependenices and see if they need to be built.
      ALWAYS ON
      EXCLUDE_FROM_MAIN ON
      USES_TERMINAL 1
    )

    if(target MATCHES "^stage[0-9]*")
      add_custom_target(${target} DEPENDS ${NEXT_TSUKI_STAGE}-${target})
    endif()

    ExternalProject_Add_StepTargets(${NEXT_TSUKI_STAGE} ${target})
  endforeach()
endif()

if (LLVM_ADD_NATIVE_VISUALIZERS_TO_SOLUTION)
  add_subdirectory(utils/TsukiVisualizers)
endif()
add_subdirectory(utils/hmaptool)

if(TSUKI_BUILT_STANDALONE)
  llvm_distribution_add_targets()
  process_llvm_pass_plugins()
endif()

set(TSUKI_INSTALL_LIBDIR_BASENAME "lib${TSUKI_LIBDIR_SUFFIX}")

configure_file(
  ${TSUKI_SOURCE_DIR}/include/tsuki/Config/config.h.cmake
  ${TSUKI_BINARY_DIR}/include/tsuki/Config/config.h)
