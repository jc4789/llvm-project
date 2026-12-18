set(LLVM_LINK_COMPONENTS
    Support
    )

add_tsuki_executable(tsukid-indexer
  IndexerMain.cpp
  )

tsuki_target_link_libraries(tsukid-indexer
  PRIVATE
  tsukiAST
  tsukiBasic
  tsukiFrontend
  tsukiIndex
  tsukiLex
  tsukiTooling
)
target_link_libraries(tsukid-indexer
  PRIVATE
  tsukiDaemon
  tsukidSupport
)
