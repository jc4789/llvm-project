add_lldb_library(lldbPluginCPPRuntime PLUGIN
  CommandObjectCPlusPlus.cpp
  CPPLanguageRuntime.cpp
  ItaniumABIRuntime.cpp
  VerboseTrapFrameRecognizer.cpp

  LINK_LIBS
    lldbBreakpoint
    lldbCore
    lldbInterpreter
    lldbPluginTypeSystemTsuki
    lldbSymbol
    lldbTarget
    lldbValueObject
  TSUKI_LIBS
    tsukiCodeGen
)
