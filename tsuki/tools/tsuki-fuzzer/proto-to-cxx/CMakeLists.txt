set(LLVM_LINK_COMPONENTS ${LLVM_TARGETS_TO_BUILD})
set(CMAKE_CXX_FLAGS ${CXX_FLAGS_NOFUZZ})

# Needed by LLVM's CMake checks because this file defines multiple targets.
set(LLVM_OPTIONAL_SOURCES proto_to_cxx.cpp proto_to_cxx_main.cpp
                          loop_proto_to_cxx.cpp loop_proto_to_cxx_main.cpp)

add_tsuki_library(tsukiProtoToCXX proto_to_cxx.cpp
                  DEPENDS tsukiCXXProto
                  LINK_LIBS tsukiCXXProto ${PROTOBUF_LIBRARIES}
                  )

add_tsuki_library(tsukiLoopProtoToCXX loop_proto_to_cxx.cpp
                  DEPENDS tsukiCXXLoopProto
                  LINK_LIBS tsukiCXXLoopProto ${PROTOBUF_LIBRARIES}
                  )
target_include_directories(tsukiProtoToCXX PRIVATE .)
target_include_directories(tsukiLoopProtoToCXX PRIVATE .)

add_tsuki_executable(tsuki-proto-to-cxx proto_to_cxx_main.cpp)
add_tsuki_executable(tsuki-loop-proto-to-cxx loop_proto_to_cxx_main.cpp)

target_link_libraries(tsuki-proto-to-cxx PRIVATE tsukiProtoToCXX)
target_link_libraries(tsuki-loop-proto-to-cxx PRIVATE tsukiLoopProtoToCXX)
