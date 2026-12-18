set(LLVM_LINK_COMPONENTS ${LLVM_TARGETS_TO_BUILD})
set(CMAKE_CXX_FLAGS ${CXX_FLAGS_NOFUZZ})

# Needed by LLVM's CMake checks because this file defines multiple targets.
set(LLVM_OPTIONAL_SOURCES loop_proto_to_llvm.cpp loop_proto_to_llvm_main.cpp)

add_tsuki_library(tsukiLoopProtoToLLVM loop_proto_to_llvm.cpp
                  DEPENDS tsukiCXXLoopProto
                  LINK_LIBS tsukiCXXLoopProto ${PROTOBUF_LIBRARIES}
                  )

add_tsuki_executable(tsuki-loop-proto-to-llvm loop_proto_to_llvm_main.cpp)

target_link_libraries(tsuki-loop-proto-to-llvm PRIVATE tsukiLoopProtoToLLVM)
