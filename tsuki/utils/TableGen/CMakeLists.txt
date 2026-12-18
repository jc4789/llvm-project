set(LLVM_LINK_COMPONENTS Support)

add_tablegen(tsuki-tblgen TSUKI
  DESTINATION "${TSUKI_TOOLS_INSTALL_DIR}"
  EXPORT Tsuki
  ASTTableGen.cpp
  CIRLoweringEmitter.cpp
  TsukiASTNodesEmitter.cpp
  TsukiASTPropertiesEmitter.cpp
  TsukiAttrEmitter.cpp
  TsukiBuiltinsEmitter.cpp
  TsukiBuiltinTemplatesEmitter.cpp
  TsukiCommentCommandInfoEmitter.cpp
  TsukiCommentHTMLNamedCharacterReferenceEmitter.cpp
  TsukiCommentHTMLTagsEmitter.cpp
  TsukiDataCollectorsEmitter.cpp
  TsukiDiagnosticsEmitter.cpp
  TsukiOpcodesEmitter.cpp
  TsukiOpenCLBuiltinEmitter.cpp
  TsukiOptionDocEmitter.cpp
  TsukiSACheckersEmitter.cpp
  TsukiSyntaxEmitter.cpp
  TsukiTypeNodesEmitter.cpp
  HLSLEmitter.cpp
  MveEmitter.cpp
  NeonEmitter.cpp
  RISCVVEmitter.cpp
  SveEmitter.cpp
  TableGen.cpp
  )

target_link_libraries(tsuki-tblgen PRIVATE tsukiSupport_tablegen)
