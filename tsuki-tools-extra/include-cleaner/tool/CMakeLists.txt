set(LLVM_LINK_COMPONENTS Support)

include_directories("../lib") # FIXME: use public APIs instead.
# Disable PCH reuse due to Tsuki issue where cl::opt<std::string> template
# instantiation is incomplete.
add_tsuki_tool(tsuki-include-cleaner IncludeCleaner.cpp DISABLE_PCH_REUSE)
tsuki_target_link_libraries(tsuki-include-cleaner PRIVATE
  tsukiBasic
  tsukiFrontend
  tsukiLex
  tsukiFormat
  tsukiSerialization
  tsukiTooling
  )
target_link_libraries(tsuki-include-cleaner PRIVATE
  tsukiIncludeCleaner
  )

