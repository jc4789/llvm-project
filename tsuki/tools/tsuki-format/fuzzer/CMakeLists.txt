set(LLVM_LINK_COMPONENTS support)

if(LLVM_USE_SANITIZE_COVERAGE)
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fsanitize=fuzzer")
endif()

add_tsuki_executable(tsuki-format-fuzzer
  EXCLUDE_FROM_ALL
  TsukiFormatFuzzer.cpp
  )

target_link_libraries(tsuki-format-fuzzer
  PRIVATE
  ${TSUKI_FORMAT_LIB_DEPS}
  ${LLVM_LIB_FUZZING_ENGINE}
  )
