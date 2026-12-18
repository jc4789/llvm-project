set(LLVM_LINK_COMPONENTS
  BinaryFormat
  Support
  TargetParser
  TextAPI
  TextAPIBinaryReader
  Option
  )

set(LLVM_TARGET_DEFINITIONS InstallAPIOpts.td)
tablegen(LLVM InstallAPIOpts.inc -gen-opt-parser-defs)
add_public_tablegen_target(InstallAPIDriverOptions)

add_tsuki_tool(tsuki-installapi
  TsukiInstallAPI.cpp
  Options.cpp

  DEPENDS
  InstallAPIDriverOptions
  GENERATE_DRIVER
  )

tsuki_target_link_libraries(tsuki-installapi
  PRIVATE
  tsukiAST
  tsukiInstallAPI
  tsukiBasic
  tsukiOptions
  tsukiDriver
  tsukiFrontend
  tsukiTooling
  tsukiSerialization
  )

