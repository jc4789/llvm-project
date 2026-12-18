set(CMAKE_CXX_FLAGS ${CXX_FLAGS_NOFUZZ})
add_tsuki_executable(tsuki-fuzzer-dictionary
  dictionary.c
  )

