set(LLVM_LINK_COMPONENTS
  ${LLVM_TARGETS_TO_BUILD}
  AllTargetsAsmParsers
  AllTargetsDescs
  AllTargetsInfos
  support
  )

add_tsuki_tool(tsuki-extdef-mapping
  TsukiExtDefMapGen.cpp
  )

tsuki_target_link_libraries(tsuki-extdef-mapping
  PRIVATE
  tsukiAST
  tsukiBasic
  tsukiCrossTU
  tsukiFrontend
  tsukiSerialization
  tsukiTooling
  )
