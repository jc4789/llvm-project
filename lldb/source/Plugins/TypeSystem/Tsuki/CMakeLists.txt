add_lldb_library(lldbPluginTypeSystemTsuki PLUGIN
  TypeSystemTsuki.cpp

  LINK_COMPONENTS
    Support
  LINK_LIBS
    lldbCore
    lldbSymbol
    lldbTarget
    lldbUtility
    lldbPluginExpressionParserTsuki
    lldbPluginSymbolFileDWARF
    lldbPluginSymbolFilePDB
    lldbPluginObjCRuntime
  TSUKI_LIBS
    tsukiAST
    tsukiBasic
    tsukiFrontend
    tsukiSema
)
