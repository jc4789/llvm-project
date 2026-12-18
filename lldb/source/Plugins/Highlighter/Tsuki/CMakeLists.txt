add_lldb_library(lldbPluginHighlighterTsuki PLUGIN
  TsukiHighlighter.cpp

  LINK_COMPONENTS
    Support
  LINK_LIBS
    lldbCore
    lldbUtility
)
