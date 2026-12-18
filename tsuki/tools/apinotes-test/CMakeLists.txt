set(LLVM_LINK_COMPONENTS
  Support)
add_tsuki_executable(apinotes-test
  APINotesTest.cpp
  )
tsuki_target_link_libraries(apinotes-test PRIVATE
  tsukiAPINotes)
