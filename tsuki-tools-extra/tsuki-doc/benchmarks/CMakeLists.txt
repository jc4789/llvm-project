set(LLVM_LINK_COMPONENTS
  Support
  )

add_benchmark(TsukiDocBenchmark TsukiDocBenchmark.cpp)

target_include_directories(TsukiDocBenchmark
  PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_link_libraries(TsukiDocBenchmark
  PRIVATE
  tsukiDoc
)
