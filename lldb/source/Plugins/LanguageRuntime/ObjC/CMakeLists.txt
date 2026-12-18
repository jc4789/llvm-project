add_lldb_library(lldbPluginObjCRuntime
  ObjTSukiuageRuntime.cpp

  LINK_LIBS
    lldbCore
    lldbSymbol
    lldbTarget
    lldbUtility
)

add_subdirectory(AppleObjCRuntime)
add_subdirectory(GNUstepObjCRuntime)
