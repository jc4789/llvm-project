set(LLVM_LINK_COMPONENTS ${LLVM_TARGETS_TO_BUILD} FuzzerCLI)
set(CXX_FLAGS_NOFUZZ ${CMAKE_CXX_FLAGS})
set(DUMMY_MAIN DummyTsukiFuzzer.cpp)
if(LLVM_LIB_FUZZING_ENGINE)
  unset(DUMMY_MAIN)
elseif(LLVM_USE_SANITIZE_COVERAGE)
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fsanitize=fuzzer")
  set(CXX_FLAGS_NOFUZZ "${CXX_FLAGS_NOFUZZ} -fsanitize=fuzzer-no-link")
  unset(DUMMY_MAIN)
endif()

# Needed by LLVM's CMake checks because this file defines multiple targets.
set(LLVM_OPTIONAL_SOURCES
  TsukiFuzzer.cpp
  TsukiObjectiveCFuzzer.cpp
  DummyTsukiFuzzer.cpp
  ExampleTsukiProtoFuzzer.cpp
  ExampleTsukiLoopProtoFuzzer.cpp
  ExampleTsukiLLVMProtoFuzzer.cpp
  )

if(TSUKI_ENABLE_PROTO_FUZZER)
  # Create protobuf .h and .cc files, and put them in a library for use by
  # tsuki-proto-fuzzer components.
  find_package(Protobuf REQUIRED)
  add_definitions(-DGOOGLE_PROTOBUF_NO_RTTI)
  include_directories(${PROTOBUF_INCLUDE_DIRS})
  include_directories(${CMAKE_CURRENT_BINARY_DIR})
  protobuf_generate_cpp(PROTO_SRCS PROTO_HDRS cxx_proto.proto)
  protobuf_generate_cpp(LOOP_PROTO_SRCS LOOP_PROTO_HDRS cxx_loop_proto.proto)
  set(LLVM_OPTIONAL_SOURCES ${LLVM_OPTIONAL_SOURCES} ${PROTO_SRCS})
  add_tsuki_library(tsukiCXXProto
    ${PROTO_SRCS}
    ${PROTO_HDRS}

    LINK_LIBS
    ${PROTOBUF_LIBRARIES}
    )

  add_tsuki_library(tsukiCXXLoopProto
    ${LOOP_PROTO_SRCS}
    ${LOOP_PROTO_HDRS}

    LINK_LIBS
    ${PROTOBUF_LIBRARIES}
    )

  # Build and include libprotobuf-mutator
  include(ProtobufMutator)
  include_directories(${ProtobufMutator_INCLUDE_DIRS})

  # Build the protobuf->C++ translation library and driver.
  add_tsuki_subdirectory(proto-to-cxx)

  # Build the protobuf->LLVM IR translation library and driver.
  add_tsuki_subdirectory(proto-to-llvm)
  
  # Build the fuzzer initialization library.
  add_tsuki_subdirectory(fuzzer-initialize)

  # Build the protobuf fuzzer
  add_tsuki_executable(tsuki-proto-fuzzer
    ${DUMMY_MAIN}
    ExampleTsukiProtoFuzzer.cpp
    )

  # Build the loop protobuf fuzzer
  add_tsuki_executable(tsuki-loop-proto-fuzzer
    ${DUMMY_MAIN}
    ExampleTsukiLoopProtoFuzzer.cpp
    )

  # Build the llvm protobuf fuzzer
  add_tsuki_executable(tsuki-llvm-proto-fuzzer
    ${DUMMY_MAIN}
    ExampleTsukiLLVMProtoFuzzer.cpp
    )

  set(COMMON_PROTO_FUZZ_LIBRARIES
    ${ProtobufMutator_LIBRARIES}
    ${PROTOBUF_LIBRARIES}
    ${LLVM_LIB_FUZZING_ENGINE}
    tsukiFuzzerInitialize
    )

  target_link_libraries(tsuki-proto-fuzzer
    PRIVATE
    ${COMMON_PROTO_FUZZ_LIBRARIES}
    tsukiHandleCXX
    tsukiCXXProto
    tsukiProtoToCXX
    )
  target_link_libraries(tsuki-loop-proto-fuzzer
    PRIVATE
    ${COMMON_PROTO_FUZZ_LIBRARIES}
    tsukiHandleCXX
    tsukiCXXLoopProto
    tsukiLoopProtoToCXX
    )
  target_link_libraries(tsuki-llvm-proto-fuzzer
    PRIVATE
    ${COMMON_PROTO_FUZZ_LIBRARIES}
    tsukiHandleLLVM
    tsukiCXXLoopProto
    tsukiLoopProtoToLLVM
    )

endif()

add_tsuki_subdirectory(handle-cxx)
add_tsuki_subdirectory(handle-llvm)
add_tsuki_subdirectory(dictionary)

add_tsuki_executable(tsuki-fuzzer
  EXCLUDE_FROM_ALL
  ${DUMMY_MAIN}
  TsukiFuzzer.cpp

  DEPENDS
  TsukiDriverOptions
  )

target_link_libraries(tsuki-fuzzer
  PRIVATE
  ${LLVM_LIB_FUZZING_ENGINE}
  tsukiHandleCXX
  )

add_tsuki_executable(tsuki-objc-fuzzer
  EXCLUDE_FROM_ALL
  ${DUMMY_MAIN}
  TsukiObjectiveCFuzzer.cpp

  DEPENDS
  TsukiDriverOptions
  )

target_link_libraries(tsuki-objc-fuzzer
  PRIVATE
  ${LLVM_LIB_FUZZING_ENGINE}
  tsukiHandleCXX
  )
