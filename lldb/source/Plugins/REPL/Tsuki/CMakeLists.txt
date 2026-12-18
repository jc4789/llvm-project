add_lldb_library(lldbPluginTsukiREPL PLUGIN
  TsukiREPL.cpp

  LINK_COMPONENTS
    Support
  LINK_LIBS
    lldbCore
    lldbDataFormatters
    lldbHost
    lldbSymbol
    lldbTarget
    lldbUtility
    lldbPluginTypeSystemTsuki
)
