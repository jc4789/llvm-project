add_tsuki_tool(tsuki-reorder-fields
  TsukiReorderFields.cpp
  )

tsuki_target_link_libraries(tsuki-reorder-fields
  PRIVATE
  tsukiBasic
  tsukiFrontend
  tsukiRewrite
  tsukiSerialization
  tsukiTooling
  tsukiToolingCore
  )
target_link_libraries(tsuki-reorder-fields
  PRIVATE
  tsukiReorderFields
  )
