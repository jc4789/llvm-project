set( LLVM_LINK_COMPONENTS
  ${LLVM_TARGETS_TO_BUILD}
  Analysis
  CodeGen
  Core
  IPO
  AggressiveInstCombine
  InstCombine
  Instrumentation
  MC
  MCParser
  ObjCARCOpts
  Option
  ScalarOpts
  Support
  TargetParser
  TransformUtils
  Vectorize
  )

# Support plugins.
if(TSUKI_PLUGIN_SUPPORT)
  set(support_plugins SUPPORT_PLUGINS)
endif()

set(TSUKI_BOLT_ALLOWLIST INSTRUMENT PERF LBR)
set(TSUKI_BOLT OFF CACHE STRING "Apply BOLT optimization to Tsuki. \
May be specified as one of ${TSUKI_BOLT_ALLOWLIST} to use a particular profiling \
  mechanism.")
string(TOUPPER "${TSUKI_BOLT}" TSUKI_BOLT)
if (TSUKI_BOLT AND NOT TSUKI_BOLT IN_LIST TSUKI_BOLT_ALLOWLIST)
    message(FATAL_ERROR "Specified TSUKI_BOLT value '${TSUKI_BOLT}' is not one of ${TSUKI_BOLT_ALLOWLIST}.")
endif()

if (TSUKI_BOLT AND NOT LLVM_BUILD_INSTRUMENTED)
  set(TSUKI_BOLT_DEPS clear-bolt-fdata llvm-bolt llvm-readobj)
  if (NOT TSUKI_BOLT STREQUAL "INSTRUMENT")
    list(APPEND TSUKI_BOLT_DEPS clear-perf-data)
  endif()
endif()

add_tsuki_tool(tsuki
  driver.cpp
  cc1_main.cpp
  cc1as_main.cpp
  cc1gen_reproducer_main.cpp

  DEPENDS
  intrinsics_gen
  # These generated headers are included transitively.
  target_parser_gen
  ${support_plugins}
  ${TSUKI_BOLT_DEPS}
  GENERATE_DRIVER
  )

setup_host_tool(tsuki TSUKI tsuki_exe tsuki_target)

tsuki_target_link_libraries(tsuki
  PRIVATE
  tsukiBasic
  tsukiCodeGen
  tsukiDriver
  tsukiFrontend
  tsukiFrontendTool
  tsukiOptions
  tsukiSerialization
  )

if(WIN32 AND NOT CYGWIN)
  # Prevent versioning if the buildhost is targeting for Win32.
else()
  set_target_properties(tsuki PROPERTIES VERSION ${TSUKI_EXECUTABLE_VERSION})
endif()

# Support plugins.
if(TSUKI_PLUGIN_SUPPORT)
  export_executable_symbols_for_plugins(tsuki)
endif()

add_dependencies(tsuki tsuki-resource-headers)

if(NOT TSUKI_LINKS_TO_CREATE)
  set(TSUKI_LINKS_TO_CREATE tsuki++ tsuki-cl tsuki-cpp)
endif()

if (TSUKI_ENABLE_HLSL)
  set(HLSL_LINK tsuki-dxc)
endif()

foreach(link ${TSUKI_LINKS_TO_CREATE} ${HLSL_LINK})
  add_tsuki_symlink(${link} tsuki)
endforeach()

# Configure plist creation for OS X.
set (TOOL_INFO_PLIST "Info.plist" CACHE STRING "Plist name")
if (APPLE)
  if (TSUKI_VENDOR)
    set(TOOL_INFO_NAME "${TSUKI_VENDOR} tsuki")
  else()
    set(TOOL_INFO_NAME "tsuki")
  endif()

  set(TOOL_INFO_UTI "${TSUKI_VENDOR_UTI}")
  set(TOOL_INFO_VERSION "${TSUKI_VERSION}")
  set(TOOL_INFO_BUILD_VERSION "${LLVM_VERSION_MAJOR}.${LLVM_VERSION_MINOR}")

  set(TOOL_INFO_PLIST_OUT "${CMAKE_CURRENT_BINARY_DIR}/${TOOL_INFO_PLIST}")

  if(LLVM_TOOL_LLVM_DRIVER_BUILD AND tsuki IN_LIST LLVM_DRIVER_TOOLS)
    set(TARGET_NAME llvm-driver)
  else()
    set(TARGET_NAME tsuki)
  endif()

  target_link_libraries(${TARGET_NAME}
    PRIVATE
    "-Wl,-sectcreate,__TEXT,__info_plist,\"${TOOL_INFO_PLIST_OUT}\"")
  configure_file("${TOOL_INFO_PLIST}.in" "${TOOL_INFO_PLIST_OUT}" @ONLY)

  set(TOOL_INFO_UTI)
  set(TOOL_INFO_NAME)
  set(TOOL_INFO_VERSION)
  set(TOOL_INFO_BUILD_VERSION)
endif()

if(TSUKI_ORDER_FILE AND
    (LLVM_LINKER_IS_APPLE OR LLVM_LINKER_IS_GOLD OR LLVM_LINKER_IS_LLD))
  include(CheckLinkerFlag)

  if (LLVM_LINKER_IS_APPLE OR (LLVM_LINKER_IS_LLD AND APPLE))
    set(LINKER_ORDER_FILE_OPTION "-Wl,-order_file,${TSUKI_ORDER_FILE}")
  elseif (LLVM_LINKER_IS_GOLD)
    set(LINKER_ORDER_FILE_OPTION "-Wl,--section-ordering-file,${TSUKI_ORDER_FILE}")
  elseif (LLVM_LINKER_IS_LLD)
    set(LINKER_ORDER_FILE_OPTION "-Wl,--symbol-ordering-file,${TSUKI_ORDER_FILE}")
  endif()

  # This is a test to ensure the actual order file works with the linker.
  check_linker_flag(CXX ${LINKER_ORDER_FILE_OPTION} LINKER_ORDER_FILE_WORKS)

  # Passing an empty order file disables some linker layout optimizations.
  # To work around this and enable workflows for re-linking when the order file
  # changes we check during configuration if the file is empty, and make it a
  # configuration dependency.
  file(READ ${TSUKI_ORDER_FILE} ORDER_FILE LIMIT 20)
  if("${ORDER_FILE}" STREQUAL "\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${TSUKI_ORDER_FILE})
  elseif(LINKER_ORDER_FILE_WORKS)
    target_link_libraries(tsuki PRIVATE ${LINKER_ORDER_FILE_OPTION})
    set_target_properties(tsuki PROPERTIES LINK_DEPENDS ${TSUKI_ORDER_FILE})
  endif()
endif()

if (TSUKI_BOLT AND NOT LLVM_BUILD_INSTRUMENTED)
  # Add a tsuki-bolt target for backwards compatibility.
  add_custom_target(tsuki-bolt DEPENDS tsuki)

  set(TSUKI_BOLT_INSTRUMENTED "tsuki-bolt.inst" CACHE STRING
    "Name of BOLT-instrumented Tsuki binary")
  set(TSUKI_INSTRUMENTED ${LLVM_RUNTIME_OUTPUT_INTDIR}/${TSUKI_BOLT_INSTRUMENTED})
  set(PERF_TRAINING_BINARY_DIR ${CMAKE_CURRENT_BINARY_DIR}/../../utils/perf-training)
  set(BOLT_FDATA ${PERF_TRAINING_BINARY_DIR}/prof.fdata)
  get_llvm_lit_path(
    lit_base_dir
    lit_file_name
    ALLOW_EXTERNAL
  )
  set(LIT_COMMAND "${lit_base_dir}/${lit_file_name}")

  set(TSUKI_BOLT_INPUTS $<TARGET_FILE:tsuki>)
  set(TSUKI_INSTRUMENTED_OUTPUTS ${TSUKI_INSTRUMENTED})

  # Add in dynamically linked libraries, if needs be. Currently only supported
  # on Linux because it relies on LD_PRELOAD for instrumentation.
  if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    if (TSUKI_LINK_TSUKI_DYLIB)
     set(TSUKI_CPP_BOLT_INSTRUMENTED "tsuki-cxx-bolt.inst" CACHE STRING
       "Name of BOLT-instrumented Tsuki library")
     set(TSUKI_CPP_INSTRUMENTED ${LLVM_RUNTIME_OUTPUT_INTDIR}/${TSUKI_CPP_BOLT_INSTRUMENTED})
     list(APPEND TSUKI_BOLT_INPUTS $<TARGET_FILE:tsuki-cpp>)
     list(APPEND TSUKI_INSTRUMENTED_OUTPUTS ${TSUKI_CPP_INSTRUMENTED})
    endif()
    if (LLVM_LINK_LLVM_DYLIB)
      set(LLVM_BOLT_INSTRUMENTED "LLVM-bolt.inst" CACHE STRING
        "Name of BOLT-instrumented LLVM library")
      set(LLVM_INSTRUMENTED ${LLVM_RUNTIME_OUTPUT_INTDIR}/${LLVM_BOLT_INSTRUMENTED})
      list(APPEND TSUKI_BOLT_INPUTS $<TARGET_FILE:LLVM>)
      list(APPEND TSUKI_INSTRUMENTED_OUTPUTS ${LLVM_INSTRUMENTED})
    endif()
  endif()

  # This POST_BUILD command is executed unconditionally even if the tsuki target
  # is already built.  We need to wrap the whole bolt optimization process in
  # a single python wrapper, so that we can first check if the binary has
  # already been optimized and then exit early with a 0 status if it has.
  add_custom_command(
    TARGET tsuki POST_BUILD
    COMMAND  "${Python3_EXECUTABLE}" ${CMAKE_CURRENT_SOURCE_DIR}/../../utils/perf-training/perf-helper.py
             bolt-optimize
             --method ${TSUKI_BOLT}
             --input "${TSUKI_BOLT_INPUTS}"
             --instrumented-output "${TSUKI_INSTRUMENTED_OUTPUTS}"
             --fdata ${BOLT_FDATA}
             --perf-training-binary-dir ${PERF_TRAINING_BINARY_DIR}
             --readelf $<TARGET_FILE:llvm-readobj>
             --bolt $<TARGET_FILE:llvm-bolt>
             --lit "${LIT_COMMAND}"
             --merge-fdata $<TARGET_FILE:merge-fdata>
    COMMENT "Optimizing Tsuki with BOLT"
    USES_TERMINAL
    VERBATIM
  )
endif()
