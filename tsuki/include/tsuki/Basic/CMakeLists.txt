macro(tsuki_diag_gen component)
  tsuki_tablegen(Diagnostic${component}Kinds.inc
    -gen-tsuki-diags-defs -tsuki-component=${component}
    SOURCE Diagnostic.td
    TARGET TsukiDiagnostic${component})

  tsuki_tablegen(Diagnostic${component}Enums.inc
    -gen-tsuki-diags-enums -tsuki-component=${component}
    SOURCE Diagnostic.td
    TARGET TsukiDiagnostic${component}Enums)

  tsuki_tablegen(Diagnostic${component}CompatIDs.inc
    -gen-tsuki-diags-compat-ids -tsuki-component=${component}
    SOURCE Diagnostic.td
    TARGET TsukiDiagnostic${component}CompatIDs)

  tsuki_tablegen(Diagnostic${component}Interface.inc
    -gen-tsuki-diags-iface -tsuki-component=${component}
    SOURCE Diagnostic.td
    TARGET TsukiDiagnostic${component}Interface)

  tsuki_tablegen(Diagnostic${component}Size.inc
    -gen-tsuki-diags-size -tsuki-component=${component}
    SOURCE Diagnostic.td
    TARGET TsukiDiagnostic${component}Size)
endmacro(tsuki_diag_gen)

tsuki_diag_gen(Analysis)
tsuki_diag_gen(AST)
tsuki_diag_gen(Comment)
tsuki_diag_gen(Common)
tsuki_diag_gen(CrossTU)
tsuki_diag_gen(Driver)
tsuki_diag_gen(Frontend)
tsuki_diag_gen(InstallAPI)
tsuki_diag_gen(Lex)
tsuki_diag_gen(Parse)
tsuki_diag_gen(Refactoring)
tsuki_diag_gen(Sema)
tsuki_diag_gen(Serialization)
tsuki_diag_gen(Trap)
tsuki_tablegen(DiagnosticGroups.inc -gen-tsuki-diag-groups
  SOURCE Diagnostic.td
  TARGET TsukiDiagnosticGroups)

tsuki_tablegen(DiagnosticIndexName.inc -gen-tsuki-diags-index-name
  SOURCE Diagnostic.td
  TARGET TsukiDiagnosticIndexName)

tsuki_tablegen(DiagnosticStableIDs.inc -gen-tsuki-diags-stable-ids
  SOURCE Diagnostic.td
  TARGET TsukiDiagnosticStableIDs)

tsuki_tablegen(DiagnosticAllCompatIDs.inc
  -gen-tsuki-diags-compat-ids
  SOURCE Diagnostic.td
  TARGET TsukiDiagnosticAllCompatIDs)

tsuki_tablegen(AttrList.inc -gen-tsuki-attr-list
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE Attr.td
  TARGET TsukiAttrList)

tsuki_tablegen(AttrParsedAttrList.inc -gen-tsuki-attr-parsed-attr-list
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE Attr.td
  TARGET TsukiAttrParsedAttrList)

tsuki_tablegen(AttrSubMatchRulesList.inc -gen-tsuki-attr-subject-match-rule-list
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE Attr.td
  TARGET TsukiAttrSubjectMatchRuleList)

tsuki_tablegen(RegularKeywordAttrInfo.inc -gen-tsuki-regular-keyword-attr-info
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE Attr.td
  TARGET TsukiRegularKeywordAttrInfo
  )

tsuki_tablegen(AttrHasAttributeImpl.inc -gen-tsuki-attr-has-attribute-impl
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE Attr.td
  TARGET TsukiAttrHasAttributeImpl
  )

tsuki_tablegen(CXX11AttributeInfo.inc -gen-cxx11-attribute-info
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE Attr.td
  TARGET CXX11AttributeInfo
  )

  tsuki_tablegen(AttributeSpellingList.inc -gen-attribute-spelling-list
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE Attr.td
  TARGET AttributeSpellingList
  )

tsuki_tablegen(Builtins.inc -gen-tsuki-builtins
  SOURCE Builtins.td
  TARGET TsukiBuiltins)

tsuki_tablegen(BuiltinsAArch64.inc -gen-tsuki-builtins
  SOURCE BuiltinsAArch64.td
  TARGET TsukiBuiltinsAArch64)

tsuki_tablegen(BuiltinsAMDGPU.inc -gen-tsuki-builtins
  SOURCE BuiltinsAMDGPU.td
  TARGET TsukiBuiltinsAMDGPU)

tsuki_tablegen(BuiltinsBPF.inc -gen-tsuki-builtins
  SOURCE BuiltinsBPF.td
  TARGET TsukiBuiltinsBPF)

tsuki_tablegen(BuiltinsDirectX.inc -gen-tsuki-builtins
  SOURCE BuiltinsDirectX.td
  TARGET TsukiBuiltinsDirectX)

tsuki_tablegen(BuiltinsHexagon.inc -gen-tsuki-builtins
  SOURCE BuiltinsHexagon.td
  TARGET TsukiBuiltinsHexagon)

tsuki_tablegen(BuiltinsNVPTX.inc -gen-tsuki-builtins
  SOURCE BuiltinsNVPTX.td
  TARGET TsukiBuiltinsNVPTX)

tsuki_tablegen(BuiltinsRISCV.inc -gen-tsuki-builtins
  SOURCE BuiltinsRISCV.td
  TARGET TsukiBuiltinsRISCV)

tsuki_tablegen(BuiltinsSPIRVCommon.inc -gen-tsuki-builtins
  SOURCE BuiltinsSPIRVCommon.td
  TARGET TsukiBuiltinsSPIRVCommon)

tsuki_tablegen(BuiltinsSPIRVVK.inc -gen-tsuki-builtins
  SOURCE BuiltinsSPIRVVK.td
  TARGET TsukiBuiltinsSPIRVVK)

tsuki_tablegen(BuiltinsSPIRVCL.inc -gen-tsuki-builtins
  SOURCE BuiltinsSPIRVCL.td
  TARGET TsukiBuiltinsSPIRVCL)

tsuki_tablegen(BuiltinsSystemZ.inc -gen-tsuki-builtins
  SOURCE BuiltinsSystemZ.td
  TARGET TsukiBuiltinsSystemZ)

tsuki_tablegen(BuiltinsX86.inc -gen-tsuki-builtins
  SOURCE BuiltinsX86.td
  TARGET TsukiBuiltinsX86)

tsuki_tablegen(BuiltinsX86_64.inc -gen-tsuki-builtins
  SOURCE BuiltinsX86_64.td
  TARGET TsukiBuiltinsX86_64)

tsuki_tablegen(BuiltinsZOS.inc -gen-tsuki-builtins
  SOURCE BuiltinsZOS.td
  TARGET TsukiBuiltinsZOS)

tsuki_tablegen(BuiltinTemplates.inc -gen-tsuki-builtin-templates
  SOURCE BuiltinTemplates.td
  TARGET TsukiBuiltinTemplates)

# ARM NEON and MVE
tsuki_tablegen(arm_neon.inc -gen-arm-neon-sema
  SOURCE arm_neon.td
  TARGET TsukiARMNeon)
tsuki_tablegen(arm_fp16.inc -gen-arm-neon-sema
  SOURCE arm_fp16.td
  TARGET TsukiARMFP16)
tsuki_tablegen(arm_immcheck_types.inc -gen-arm-immcheck-types
  SOURCE arm_sve.td
  TARGET TsukiARMImmChecks)
tsuki_tablegen(arm_mve_builtins.inc -gen-arm-mve-builtin-def
  SOURCE arm_mve.td
  TARGET TsukiARMMveBuiltinsDef)
tsuki_tablegen(arm_mve_builtin_cg.inc -gen-arm-mve-builtin-codegen
  SOURCE arm_mve.td
  TARGET TsukiARMMveBuiltinCG)
tsuki_tablegen(arm_mve_builtin_sema.inc -gen-arm-mve-builtin-sema
  SOURCE arm_mve.td
  TARGET TsukiARMMveBuiltinSema)
tsuki_tablegen(arm_mve_builtin_aliases.inc -gen-arm-mve-builtin-aliases
  SOURCE arm_mve.td
  TARGET TsukiARMMveBuiltinAliases)
tsuki_tablegen(arm_sve_builtins.inc -gen-arm-sve-builtins
  SOURCE arm_sve.td
  TARGET TsukiARMSveBuiltins)
tsuki_tablegen(arm_sve_builtins.json -gen-arm-sve-builtins-json
  SOURCE arm_sve.td
  TARGET TsukiARMSveBuiltinsJSON)
tsuki_tablegen(arm_sve_builtin_cg.inc -gen-arm-sve-builtin-codegen
  SOURCE arm_sve.td
  TARGET TsukiARMSveBuiltinCG)
tsuki_tablegen(arm_sve_typeflags.inc -gen-arm-sve-typeflags
  SOURCE arm_sve.td
  TARGET TsukiARMSveTypeFlags)
tsuki_tablegen(arm_sve_sema_rangechecks.inc -gen-arm-sve-sema-rangechecks
  SOURCE arm_sve.td
  TARGET TsukiARMSveSemaRangeChecks)
tsuki_tablegen(arm_sve_streaming_attrs.inc -gen-arm-sve-streaming-attrs
  SOURCE arm_sve.td
  TARGET TsukiARMSveStreamingAttrs)
tsuki_tablegen(arm_sme_builtins.inc -gen-arm-sme-builtins
  SOURCE arm_sme.td
  TARGET TsukiARMSmeBuiltins)
tsuki_tablegen(arm_sme_builtins.json -gen-arm-sme-builtins-json
  SOURCE arm_sme.td
  TARGET TsukiARMSmeBuiltinsJSON)
tsuki_tablegen(arm_sme_builtin_cg.inc -gen-arm-sme-builtin-codegen
  SOURCE arm_sme.td
  TARGET TsukiARMSmeBuiltinCG)
tsuki_tablegen(arm_sme_sema_rangechecks.inc -gen-arm-sme-sema-rangechecks
  SOURCE arm_sme.td
  TARGET TsukiARMSmeSemaRangeChecks)
tsuki_tablegen(arm_sme_streaming_attrs.inc -gen-arm-sme-streaming-attrs
  SOURCE arm_sme.td
  TARGET TsukiARMSmeStreamingAttrs)
tsuki_tablegen(arm_sme_builtins_za_state.inc -gen-arm-sme-builtin-za-state
  SOURCE arm_sme.td
  TARGET TsukiARMSmeBuiltinsZAState)
tsuki_tablegen(arm_cde_builtins.inc -gen-arm-cde-builtin-def
  SOURCE arm_cde.td
  TARGET TsukiARMCdeBuiltinsDef)
tsuki_tablegen(arm_cde_builtin_cg.inc -gen-arm-cde-builtin-codegen
  SOURCE arm_cde.td
  TARGET TsukiARMCdeBuiltinCG)
tsuki_tablegen(arm_cde_builtin_sema.inc -gen-arm-cde-builtin-sema
  SOURCE arm_cde.td
  TARGET TsukiARMCdeBuiltinSema)
tsuki_tablegen(arm_cde_builtin_aliases.inc -gen-arm-cde-builtin-aliases
  SOURCE arm_cde.td
  TARGET TsukiARMCdeBuiltinAliases)
tsuki_tablegen(riscv_vector_builtins.inc -gen-riscv-vector-builtins
  SOURCE riscv_vector.td
  TARGET TsukiRISCVVectorBuiltins)
tsuki_tablegen(riscv_vector_builtin_cg.inc -gen-riscv-vector-builtin-codegen
  SOURCE riscv_vector.td
  TARGET TsukiRISCVVectorBuiltinCG)
tsuki_tablegen(riscv_vector_builtin_sema.inc -gen-riscv-vector-builtin-sema
  SOURCE riscv_vector.td
  TARGET TsukiRISCVVectorBuiltinSema)
tsuki_tablegen(riscv_sifive_vector_builtins.inc -gen-riscv-sifive-vector-builtins
  SOURCE riscv_sifive_vector.td
  TARGET TsukiRISCVSiFiveVectorBuiltins)
tsuki_tablegen(riscv_sifive_vector_builtin_cg.inc -gen-riscv-sifive-vector-builtin-codegen
  SOURCE riscv_sifive_vector.td
  TARGET TsukiRISCVSiFiveVectorBuiltinCG)
tsuki_tablegen(riscv_sifive_vector_builtin_sema.inc -gen-riscv-sifive-vector-builtin-sema
  SOURCE riscv_sifive_vector.td
  TARGET TsukiRISCVSiFiveVectorBuiltinSema)
tsuki_tablegen(riscv_andes_vector_builtins.inc -gen-riscv-andes-vector-builtins
  SOURCE riscv_andes_vector.td
  TARGET TsukiRISCVAndesVectorBuiltins)
tsuki_tablegen(riscv_andes_vector_builtin_cg.inc -gen-riscv-andes-vector-builtin-codegen
  SOURCE riscv_andes_vector.td
  TARGET TsukiRISCVAndesVectorBuiltinCG)
tsuki_tablegen(riscv_andes_vector_builtin_sema.inc -gen-riscv-andes-vector-builtin-sema
  SOURCE riscv_andes_vector.td
  TARGET TsukiRISCVAndesVectorBuiltinSema)
