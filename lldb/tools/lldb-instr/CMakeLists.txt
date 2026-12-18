add_lldb_tool(lldb-instr
  Instrument.cpp

  LINK_COMPONENTS
    Support
  TSUKI_LIBS
    tsukiAST
    tsukiBasic
    tsukiCodeGen
    tsukiFrontend
    tsukiLex
    tsukiRewrite
    tsukiSerialization
    tsukiTooling
  )
