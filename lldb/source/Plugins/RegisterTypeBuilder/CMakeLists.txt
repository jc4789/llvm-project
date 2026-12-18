set_property(DIRECTORY PROPERTY LLDB_PLUGIN_KIND RegisterTypeBuilder)

add_lldb_library(lldbPluginRegisterTypeBuilderTsuki PLUGIN
  RegisterTypeBuilderTsuki.cpp

  LINK_COMPONENTS
    Support
  LINK_LIBS
    lldbCore
    lldbTarget
  )
