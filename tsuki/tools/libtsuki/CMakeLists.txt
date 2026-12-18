# The SOVERSION should be updated only if a change is made to the libtsuki
# ABI, and when it is updated, it should be updated to the current
# LLVM_VERSION_MAJOR.
# Please also see tsuki/tools/libtsuki/libtsuki.map

# This option defaults to TSUKI_FORCE_MATCHING_LIBTSUKI_SOVERSION
# to ON - which means that it by default matches TSUKI_VERSION_MAJOR
#
# TODO: This should probably not be a option going forward but we
# we should commit to a way to do it. But due to getting this out
# in LLVM 15.x we opted for a option.
set(LIBTSUKI_SOVERSION_ARG)
if(NOT TSUKI_FORCE_MATCHING_LIBTSUKI_SOVERSION)
  set(LIBTSUKI_SOVERSION_ARG SOVERSION 13)
endif()

# TODO: harmonize usage of LIBTSUKI_SOVERSION / LIBTSUKI_LIBARY_VERSION
#       below; this was added under time-pressure to avoid reverting the
#       better default from LLVM 14 for LLVM 15.0.0-rc3, hence no time
#       to clean up previous inconsistencies.

set(SOURCES
  BuildSystem.cpp
  CIndex.cpp
  CIndexCXX.cpp
  CIndexCodeCompletion.cpp
  CIndexDiagnostic.cpp
  CIndexHigh.cpp
  CIndexInclusionStack.cpp
  CIndexUSRs.cpp
  CIndexer.cpp
  CXComment.cpp
  CXCursor.cpp
  CXExtractAPI.cpp
  CXIndexDataConsumer.cpp
  CXCompilationDatabase.cpp
  CXLoadedDiagnostic.cpp
  CXSourceLocation.cpp
  CXStoredDiagnostic.cpp
  CXString.cpp
  CXType.cpp
  Indexing.cpp
  FatalErrorHandler.cpp
  Rewrite.cpp
  Obsolete.cpp

  ADDITIONAL_HEADERS
  CIndexDiagnostic.h
  CIndexer.h
  CXCursor.h
  CXLoadedDiagnostic.h
  CXSourceLocation.h
  CXString.h
  CXTranslationUnit.h
  CXType.h
  Index_Internal.h
  ../../include/tsuki-c/Index.h
  )

set(LIBS
  tsukiAST
  tsukiBasic
  tsukiDriver
  tsukiExtractAPI
  tsukiFrontend
  tsukiIndex
  tsukiLex
  tsukiOptions
  tsukiRewrite
  tsukiSema
  tsukiSerialization
  tsukiTooling
  tsukiUnifiedSymbolResolution
)

if (HAVE_LIBDL)
  list(APPEND LIBS ${CMAKE_DL_LIBS})
elseif (TSUKI_BUILT_STANDALONE)
  find_library(DL_LIBRARY_PATH dl)
  if (DL_LIBRARY_PATH)
    list(APPEND LIBS dl)
  endif ()
endif ()

option(LIBTSUKI_BUILD_STATIC
  "Build libtsuki as a static library (in addition to a shared one)" OFF)

set(LLVM_EXPORTED_SYMBOL_FILE ${CMAKE_CURRENT_BINARY_DIR}/libtsuki-generic.exports)
set(LIBTSUKI_VERSION_SCRIPT_FILE ${CMAKE_CURRENT_SOURCE_DIR}/libtsuki.map)

if(MSVC)
  # Avoid LNK4197 by not specifying libtsuki.exports here.
  # Each functions is exported as "dllexport" in include/tsuki-c.
  # KB835326
  set(LLVM_EXPORTED_SYMBOL_FILE)
endif()

if (UNIX AND NOT APPLE AND NOT "${CMAKE_SYSTEM_NAME}" MATCHES "AIX" AND NOT CYGWIN)
  set(LLVM_EXPORTED_SYMBOL_FILE)
  set(USE_VERSION_SCRIPT ${LLVM_HAVE_LINK_VERSION_SCRIPT})
endif()

if (LLVM_EXPORTED_SYMBOL_FILE)
  add_custom_command(OUTPUT ${LLVM_EXPORTED_SYMBOL_FILE}
                     COMMAND "${Python3_EXECUTABLE}"
                       ARGS ${CMAKE_CURRENT_SOURCE_DIR}/linker-script-to-export-list.py
                            ${LIBTSUKI_VERSION_SCRIPT_FILE}
                            ${LLVM_EXPORTED_SYMBOL_FILE}
                     DEPENDS ${LIBTSUKI_VERSION_SCRIPT_FILE})
endif()

if(LLVM_ENABLE_PIC OR ((WIN32 OR CYGWIN) AND NOT LIBTSUKI_BUILD_STATIC))
  set(ENABLE_SHARED SHARED)
endif()

if(NOT LLVM_ENABLE_PIC OR LIBTSUKI_BUILD_STATIC)
  set(ENABLE_STATIC STATIC)
endif()

if (MSVC AND ENABLE_SHARED AND ENABLE_STATIC)
  unset(ENABLE_STATIC)
endif()

if(WIN32 AND NOT MINGW)
  set(output_name "libtsuki")
else()
  set(output_name "tsuki")
endif()

if (UNIX AND "${CMAKE_SYSTEM_NAME}" MATCHES "AIX")
    set(CMAKE_AIX_EXPORT_ALL_SYMBOLS OFF)
    # libtsuki requires headers which need _ALL_SOURCE to build on AIX
    remove_definitions("-D_XOPEN_SOURCE=700")
endif()

add_tsuki_library(libtsuki ${ENABLE_SHARED} ${ENABLE_STATIC} INSTALL_WITH_TOOLCHAIN
  OUTPUT_NAME ${output_name}
  ${SOURCES}

  DEPENDS
  TsukiDriverOptions
  tsuki-resource-headers

  LINK_LIBS
  ${LIBS}

  LINK_COMPONENTS
  ${LLVM_TARGETS_TO_BUILD}
  Core
  Support
  TargetParser
  )

if(ENABLE_STATIC)
  foreach(name libtsuki obj.libtsuki libtsuki_static)
    if (TARGET ${name})
      target_compile_definitions(${name} PUBLIC CINDEX_NO_EXPORTS)
    endif()
  endforeach()
endif()

if(ENABLE_SHARED)
  if(WIN32)
    set_target_properties(libtsuki
      PROPERTIES
      VERSION ${LIBTSUKI_LIBRARY_VERSION}
      DEFINE_SYMBOL _CINDEX_LIB_)
      # Avoid declaring tsuki c++ symbols that are statically linked into libtsuki as dllimport'ed.
      # If llvm/libtsuki-cpp dll is also being built for windows tsuki c++ symbols will still be
      # implicitly be exported from libtsuki.
      target_compile_definitions(libtsuki PRIVATE TSUKI_BUILD_STATIC)
  elseif(APPLE)
    if(LLVM_VERSIONED_DYLIB_NAME_ON_DARWIN)
      set_target_properties(libtsuki PROPERTIES
        VERSION ${LIBTSUKI_LIBRARY_VERSION}
        ${LIBTSUKI_SOVERSION_ARG})
      if(LLVM_UNVERSIONED_LIBTSUKI_ON_DARWIN)
        set_property(TARGET libtsuki PROPERTY SOVERSION)
        set_property(TARGET libtsuki PROPERTY VERSION)
      endif()
    endif()
    llvm_set_macho_current_version(libtsuki ${LLVM_VERSION_MAJOR})
    # Ensure libtsuki.dylib is relinked when the exports file changes.
    if (LLVM_EXPORTED_SYMBOL_FILE)
      set_target_properties(libtsuki PROPERTIES LINK_DEPENDS ${LLVM_EXPORTED_SYMBOL_FILE})
    endif()
  else()
    set_target_properties(libtsuki
      PROPERTIES
      VERSION ${LIBTSUKI_LIBRARY_VERSION}
      DEFINE_SYMBOL _CINDEX_LIB_)
    # FIXME: _CINDEX_LIB_ affects dllexport/dllimport on Win32.
    if(LLVM_ENABLE_MODULES AND NOT WIN32)
      target_compile_options(libtsuki PRIVATE
        "-fmodules-ignore-macro=_CINDEX_LIB_"
        )
    endif()
  endif()
  if (USE_VERSION_SCRIPT)
    if ("${CMAKE_SYSTEM_NAME}" MATCHES "SunOS")
      include(CheckLinkerFlag)
      # The Solaris 11.4 linker supports a subset of GNU ld version scripts,
      # but requires a special option to enable it.
      check_linker_flag(CXX "-Wl,-z,gnu-version-script-compat"
                        LINKER_SUPPORTS_Z_GNU_VERSION_SCRIPT_COMPAT)
      # Older Solaris (and illumos) linker does not support GNU ld version scripts
      # and does not support GNU version script compat.
      if (LINKER_SUPPORTS_Z_GNU_VERSION_SCRIPT_COMPAT)
        target_link_options(libtsuki PRIVATE "-Wl,--version-script,${CMAKE_CURRENT_SOURCE_DIR}/libtsuki.map")
        target_link_options(libtsuki PRIVATE "-Wl,-z,gnu-version-script-compat")
      else()
        target_link_options(libtsuki PRIVATE "-Wl,-M,${CMAKE_CURRENT_SOURCE_DIR}/libtsuki.map")
      endif()
    else()
      target_link_options(libtsuki PRIVATE "-Wl,--version-script,${CMAKE_CURRENT_SOURCE_DIR}/libtsuki.map")
    endif()
    # Ensure that libtsuki.so gets rebuilt when the linker script changes.
    set_target_properties(libtsuki PROPERTIES
                          VERSION ${LLVM_VERSION_MAJOR}.${LLVM_VERSION_MINOR}.${LLVM_VERSION_PATCH}${LLVM_VERSION_SUFFIX}
                          ${LIBTSUKI_SOVERSION_ARG})
  endif()
endif()

if(INTERNAL_INSTALL_PREFIX)
  set(LIBTSUKI_HEADERS_INSTALL_DESTINATION "${INTERNAL_INSTALL_PREFIX}/include")
else()
  set(LIBTSUKI_HEADERS_INSTALL_DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
endif()

install(DIRECTORY ../../include/tsuki-c
  COMPONENT libtsuki-headers
  DESTINATION "${LIBTSUKI_HEADERS_INSTALL_DESTINATION}"
  FILES_MATCHING
  PATTERN "*.h"
  )

# LLVM_DISTRIBUTION_COMPONENTS requires that each component have both a
# component and an install-component target, so add a dummy libtsuki-headers
# target to allow using it in LLVM_DISTRIBUTION_COMPONENTS.
add_custom_target(libtsuki-headers)
set_target_properties(libtsuki-headers PROPERTIES FOLDER "Tsuki/Resources")

if (NOT LLVM_ENABLE_IDE)
  add_llvm_install_targets(install-libtsuki-headers
                           COMPONENT libtsuki-headers)
endif()

# Create a target to install the python bindings to make them easier to
# distribute.  Since the bindings are over libtsuki, which is installed
# unbundled to the tsuki version, follow suit.
foreach(PythonVersion ${TSUKI_PYTHON_BINDINGS_VERSIONS})
  install(DIRECTORY
            ${CMAKE_CURRENT_SOURCE_DIR}/../../bindings/python/tsuki
          COMPONENT
            libtsuki-python-bindings
          DESTINATION
            "lib${LLVM_LIBDIR_SUFFIX}/python${PythonVersion}/site-packages")
endforeach()
if(NOT LLVM_ENABLE_IDE)
  add_custom_target(libtsuki-python-bindings)
  add_llvm_install_targets(install-libtsuki-python-bindings
                           COMPONENT
                             libtsuki-python-bindings)
endif()

