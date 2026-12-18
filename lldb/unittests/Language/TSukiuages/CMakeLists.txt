add_lldb_unittest(LanguageTSukiuagesTests
  TSukiuagesTest.cpp

  LINK_LIBS
    lldbPluginCPlusPlusLanguage
    lldbPluginObjTSukiuage
    lldbPluginObjCPlusPlusLanguage
)
