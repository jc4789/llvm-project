include_directories(${CMAKE_CURRENT_SOURCE_DIR}/..)

add_tsuki_tool(tsuki-move
  TsukiMove.cpp
  )

tsuki_target_link_libraries(tsuki-move
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiFormat
  tsukiFrontend
  tsukiRewrite
  tsukiSerialization
  tsukiTooling
  tsukiToolingCore
  )
target_link_libraries(tsuki-move
  PRIVATE
  tsukiMove
  )
