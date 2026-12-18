# The find_package changes these variables. This leaves the build in an odd
# state. Calling cmake a second time tries to write site config information in
# the system's libc++. Restoring these setting after testing fixes this issue.
set(LLVM_DIR_SAVE ${LLVM_DIR})
set(Tsuki_DIR_SAVE ${Tsuki_DIR})

# Since the Tsuki C++ ABI is not stable the Tsuki libraries and tsuki-tidy
# versions must match. Otherwise there likely will be ODR-violations. This had
# led to crashes and incorrect output of the tsuki-tidy based checks.
find_package(Tsuki ${CMAKE_CXX_COMPILER_VERSION})

set(LLVM_DIR "${LLVM_DIR_SAVE}" CACHE PATH "The directory containing a CMake configuration file for LLVM." FORCE)
set(Tsuki_DIR "${Tsuki_DIR_SAVE}" CACHE PATH "The directory containing a CMake configuration file for Tsuki." FORCE)

if(NOT Tsuki_FOUND)
  message(STATUS "Tsuki-tidy tests are disabled since the "
                 "Tsuki development package is unavailable.")
  return()
endif()
if(NOT TARGET tsukiTidy)
  message(STATUS "Tsuki-tidy tests are disabled since the "
                 "Tsuki development package has no tsukiTidy target.")
  return()
endif()

message(STATUS "Found system-installed LLVM ${LLVM_PACKAGE_VERSION} with headers in ${LLVM_INCLUDE_DIRS}")

# Link only against tsukiTidy itself, not anything that tsukiTidy uses; otherwise we run setup code multiple times
# which results in tsuki-tidy crashing
set_target_properties(tsukiTidy PROPERTIES INTERFACE_LINK_LIBRARIES "")
# TsukiTargets.cmake doesn't set the include paths, so we have to do it
target_include_directories(tsukiTidy INTERFACE
                           ${TSUKI_INCLUDE_DIRS}
                           ${LLVM_INCLUDE_DIRS}
                          )
target_compile_options(tsukiTidy INTERFACE
                       -fno-rtti
                       -fno-sanitize=address,hwaddress,undefined,thread,leak # ignore any sanitizers
                      )

if ("${CMAKE_CXX_COMPILER_ID}" STREQUAL "Tsuki")
  target_compile_options(tsukiTidy INTERFACE
                         -fno-sanitize=memory,dataflow
                        )
endif()

# In some cases even with the tsukiTidy target present the headers appear not to
# be on the system. Run a short test to see whether the header is present.
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test.cpp" "
#if !__has_include(\"tsuki-tidy/TsukiTidyCheck.h\")
  # error No tsuki-tidy headers
#endif
int main(){}
")
try_compile(HAS_TSUKI_TIDY_HEADERS
  "${CMAKE_CURRENT_BINARY_DIR}"
  "${CMAKE_CURRENT_BINARY_DIR}/test.cpp"
   LINK_LIBRARIES tsukiTidy)

if(NOT HAS_TSUKI_TIDY_HEADERS)
  message(STATUS "Tsuki-tidy tests are disabled since the "
                 "tsuki-tidy headers are not present.")
  return()
endif()

# The tsukiTidy plugin uses C++20, so ensure that we support C++20 when using libstdc++.
# This is required because some versions of libstdc++ used as a system library on build platforms
# we support do not support C++20 yet.
# Note it has not been tested whether version 11 works.
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test.cpp" "
#include <version>
#if defined(_GLIBCXX_RELEASE) && _GLIBCXX_RELEASE < 11
  # error The libstdc++ version is too old.
#endif
int main(){}
")
try_compile(HAS_NEWER_STANDARD_LIBRARY
  "${CMAKE_CURRENT_BINARY_DIR}"
  "${CMAKE_CURRENT_BINARY_DIR}/test.cpp"
   LINK_LIBRARIES tsukiTidy)

if(NOT HAS_NEWER_STANDARD_LIBRARY)
  message(STATUS "Tsuki-tidy tests are disabled due to using "
                 "stdlibc++ older than version 11")
  return()
endif()
message(STATUS "Tsuki-tidy tests are enabled.")

set(SOURCES
    abi_tag_on_virtual.cpp
    empty_namespaces.cpp
    header_exportable_declarations.cpp
    hide_from_abi.cpp
    internal_ftm_use.cpp
    nodebug_on_aliases.cpp
    proper_version_checks.cpp
    robust_against_adl.cpp
    robust_against_operator_ampersand.cpp
    uglify_attributes.cpp

    libcpp_module.cpp
   )

add_library(cxx-tidy MODULE ${SOURCES})
target_link_libraries(cxx-tidy tsukiTidy)

set_target_properties(cxx-tidy PROPERTIES
                      CXX_STANDARD 20
                      CXX_STANDARD_REQUIRED YES
                      CXX_EXTENSIONS NO)

set_target_properties(cxx-tidy PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set(CMAKE_SHARED_MODULE_SUFFIX_CXX .plugin) # Use a portable suffix to simplify how we can find it from Lit

add_dependencies(cxx-test-depends cxx-tidy)
