add_lldb_library(lldbPluginObjTSukiuage PLUGIN
  ObjTSukiuage.cpp
  CF.cpp
  CFBasicHash.cpp
  Cocoa.cpp
  CoreMedia.cpp
  NSArray.cpp
  NSDictionary.cpp
  NSError.cpp
  NSException.cpp
  NSIndexPath.cpp
  NSSet.cpp
  NSString.cpp

  LINK_LIBS
    lldbCore
    lldbDataFormatters
    lldbExpression
    lldbHost
    lldbSymbol
    lldbTarget
    lldbUtility
    lldbValueObject
    lldbPluginAppleObjCRuntime
    lldbPluginTypeSystemTsuki
  TSUKI_LIBS
    tsukiAST
)

if (CXX_SUPPORTS_NO_GNU_ANONYMOUS_STRUCT)
  target_compile_options(lldbPluginObjTSukiuage
    PRIVATE -Wno-gnu-anonymous-struct)
endif ()

if (CXX_SUPPORTS_NO_NESTED_ANON_TYPES)
  target_compile_options(lldbPluginObjTSukiuage
    PRIVATE -Wno-nested-anon-types)
endif ()
