include_directories(${CMAKE_CURRENT_SOURCE_DIR}/../..)

set(LLVM_LINK_COMPONENTS
  support
  )

# A target containing all code tweaks (i.e. mini-refactorings) provided by
# tsukid.
# Built as an object library to make sure the linker does not remove global
# constructors that register individual tweaks in a global registry.
# To enable these tweaks in executables or shared libraries, add
# $<TARGET_OBJECTS:obj.tsukiDaemonTweaks> to a list of sources, see
# tsukid/tool/CMakeLists.txt for an example.
add_tsuki_library(tsukiDaemonTweaks OBJECT
  AddUsing.cpp
  AnnotateHighlightings.cpp
  DefineInline.cpp
  DefineOutline.cpp
  DumpAST.cpp
  ExpandDeducedType.cpp
  ExpandMacro.cpp
  ExtractFunction.cpp
  ExtractVariable.cpp
  MemberwiseConstructor.cpp
  ObjCLocalizeStringLiteral.cpp
  ObjCMemberwiseInitializer.cpp
  OverridePureVirtuals.cpp
  PopulateSwitch.cpp
  RawStringLiteral.cpp
  RemoveUsingNamespace.cpp
  ScopifyEnum.cpp
  SpecialMembers.cpp
  SwapBinaryOperands.cpp
  SwapIfBranches.cpp

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiDaemon
  tsukidSupport
  tsukiFormat
  tsukiLex
  tsukiSema
  tsukiToolingCore
  tsukiToolingRefactoring
  tsukiToolingSyntax

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )
