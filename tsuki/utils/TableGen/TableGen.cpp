//===-- TableGen.cpp - Top-Level TableGen implementation for Tsuki --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file contains the main function for Tsuki's TableGen.
//
//===----------------------------------------------------------------------===//

#include "ASTTableGen.h"
#include "TableGenBackends.h" // Declares all backends.
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/ManagedStatic.h"
#include "llvm/Support/PrettyStackTrace.h"
#include "llvm/Support/Signals.h"
#include "llvm/TableGen/Main.h"
#include "llvm/TableGen/Record.h"

using namespace llvm;
using namespace tsuki;

enum ActionType {
  PrintRecords,
  DumpJSON,
  GenCIRLowering,
  GenTsukiAttrClasses,
  GenTsukiAttrParserStringSwitches,
  GenTsukiAttrSubjectMatchRulesParserStringSwitches,
  GenTsukiAttrImpl,
  GenTsukiAttrList,
  GenTsukiAttrDocTable,
  GenTsukiAttrSubjectMatchRuleList,
  GenTsukiAttrPCHRead,
  GenTsukiAttrPCHWrite,
  GenTsukiRegularKeywordAttributeInfo,
  GenTsukiAttrHasAttributeImpl,
  GenTsukiAttrSpellingListIndex,
  GenTsukiAttrASTVisitor,
  GenTsukiAttrTemplateInstantiate,
  GenTsukiAttrParsedAttrList,
  GenTsukiAttrParsedAttrImpl,
  GenTsukiAttrParsedAttrKinds,
  GenTsukiAttrIsTypeDependent,
  GenTsukiAttrTextNodeDump,
  GenTsukiAttrNodeTraverse,
  GenTsukiAttrUndocumentedAttrList,
  GenTsukiBasicReader,
  GenTsukiBasicWriter,
  GenTsukiBuiltins,
  GenTsukiBuiltinTemplates,
  GenTsukiDiagsCompatIDs,
  GenTsukiDiagsDefs,
  GenTsukiDiagsEnums,
  GenTsukiDiagGroups,
  GenTsukiDiagsIndexName,
  GenTsukiDiagsStableIDs,
  GenTsukiDiagsInterface,
  GenTsukiDiagsSize,
  GenTsukiCommentNodes,
  GenTsukiDeclNodes,
  GenTsukiStmtNodes,
  GenTsukiTypeNodes,
  GenTsukiTypeReader,
  GenTsukiTypeWriter,
  GenTsukiOpcodes,
  GenTsukiSACheckers,
  GenTsukiSyntaxNodeList,
  GenTsukiSyntaxNodeClasses,
  GenTsukiCommentHTMLTags,
  GenTsukiCommentHTMLTagsProperties,
  GenTsukiCommentHTMLNamedCharacterReferences,
  GenTsukiCommentCommandInfo,
  GenTsukiCommentCommandList,
  GenTsukiOpenCLBuiltins,
  GenTsukiOpenCLBuiltinHeader,
  GenTsukiOpenCLBuiltinTests,
  GenCXX11AttributeInfo,
  GenAttributeSpellingList,
  GenArmNeon,
  GenArmFP16,
  GenArmBF16,
  GenArmVectorType,
  GenArmNeonSema,
  GenArmNeonTest,
  GenArmImmCheckTypes,
  GenArmMveHeader,
  GenArmMveBuiltinDef,
  GenArmMveBuiltinSema,
  GenArmMveBuiltinCG,
  GenArmMveBuiltinAliases,
  GenArmSveHeader,
  GenArmSveBuiltins,
  GenArmSveBuiltinsJSON,
  GenArmSveBuiltinCG,
  GenArmSveTypeFlags,
  GenArmSveRangeChecks,
  GenArmSveStreamingAttrs,
  GenArmSmeHeader,
  GenArmSmeBuiltins,
  GenArmSmeBuiltinsJSON,
  GenArmSmeBuiltinCG,
  GenArmSmeRangeChecks,
  GenArmSmeStreamingAttrs,
  GenArmSmeBuiltinZAState,
  GenArmCdeHeader,
  GenArmCdeBuiltinDef,
  GenArmCdeBuiltinSema,
  GenArmCdeBuiltinCG,
  GenArmCdeBuiltinAliases,
  GenRISCVVectorHeader,
  GenRISCVVectorBuiltins,
  GenRISCVVectorBuiltinCG,
  GenRISCVVectorBuiltinSema,
  GenRISCVSiFiveVectorBuiltins,
  GenRISCVSiFiveVectorBuiltinCG,
  GenRISCVSiFiveVectorBuiltinSema,
  GenRISCVAndesVectorBuiltins,
  GenRISCVAndesVectorBuiltinCG,
  GenRISCVAndesVectorBuiltinSema,
  GenHLSLAliasIntrinsics,
  GenHLSLInlineIntrinsics,
  GenAttrDocs,
  GenBuiltinDocs,
  GenDiagDocs,
  GenOptDocs,
  GenDataCollectors,
  GenTestPragmaAttributeSupportedAttributes
};

namespace {
cl::opt<ActionType> Action(
    cl::desc("Action to perform:"),
    cl::values(
        clEnumValN(PrintRecords, "print-records",
                   "Print all records to stdout (default)"),
        clEnumValN(DumpJSON, "dump-json",
                   "Dump all records as machine-readable JSON"),
        clEnumValN(GenCIRLowering, "gen-cir-lowering",
                   "Generate CIR operation lowering patterns"),
        clEnumValN(GenTsukiAttrClasses, "gen-tsuki-attr-classes",
                   "Generate tsuki attribute clases"),
        clEnumValN(GenTsukiAttrParserStringSwitches,
                   "gen-tsuki-attr-parser-string-switches",
                   "Generate all parser-related attribute string switches"),
        clEnumValN(GenTsukiAttrSubjectMatchRulesParserStringSwitches,
                   "gen-tsuki-attr-subject-match-rules-parser-string-switches",
                   "Generate all parser-related attribute subject match rule"
                   "string switches"),
        clEnumValN(GenTsukiAttrImpl, "gen-tsuki-attr-impl",
                   "Generate tsuki attribute implementations"),
        clEnumValN(GenTsukiAttrList, "gen-tsuki-attr-list",
                   "Generate a tsuki attribute list"),
        clEnumValN(GenTsukiAttrDocTable, "gen-tsuki-attr-doc-table",
                   "Generate a table of attribute documentation"),
        clEnumValN(GenTsukiAttrSubjectMatchRuleList,
                   "gen-tsuki-attr-subject-match-rule-list",
                   "Generate a tsuki attribute subject match rule list"),
        clEnumValN(GenTsukiAttrPCHRead, "gen-tsuki-attr-pch-read",
                   "Generate tsuki PCH attribute reader"),
        clEnumValN(GenTsukiAttrPCHWrite, "gen-tsuki-attr-pch-write",
                   "Generate tsuki PCH attribute writer"),
        clEnumValN(GenTsukiRegularKeywordAttributeInfo,
                   "gen-tsuki-regular-keyword-attr-info",
                   "Generate a list of regular keyword attributes with info "
                   "about their arguments"),
        clEnumValN(GenTsukiAttrHasAttributeImpl,
                   "gen-tsuki-attr-has-attribute-impl",
                   "Generate a tsuki attribute spelling list"),
        clEnumValN(GenTsukiAttrSpellingListIndex,
                   "gen-tsuki-attr-spelling-index",
                   "Generate a tsuki attribute spelling index"),
        clEnumValN(GenTsukiAttrASTVisitor, "gen-tsuki-attr-ast-visitor",
                   "Generate a recursive AST visitor for tsuki attributes"),
        clEnumValN(GenTsukiAttrTemplateInstantiate,
                   "gen-tsuki-attr-template-instantiate",
                   "Generate a tsuki template instantiate code"),
        clEnumValN(GenTsukiAttrParsedAttrList,
                   "gen-tsuki-attr-parsed-attr-list",
                   "Generate a tsuki parsed attribute list"),
        clEnumValN(GenTsukiAttrParsedAttrImpl,
                   "gen-tsuki-attr-parsed-attr-impl",
                   "Generate the tsuki parsed attribute helpers"),
        clEnumValN(GenTsukiAttrParsedAttrKinds,
                   "gen-tsuki-attr-parsed-attr-kinds",
                   "Generate a tsuki parsed attribute kinds"),
        clEnumValN(GenTsukiAttrIsTypeDependent,
                   "gen-tsuki-attr-is-type-dependent",
                   "Generate tsuki is type dependent attribute code"),
        clEnumValN(GenTsukiAttrTextNodeDump, "gen-tsuki-attr-text-node-dump",
                   "Generate tsuki attribute text node dumper"),
        clEnumValN(GenTsukiAttrNodeTraverse, "gen-tsuki-attr-node-traverse",
                   "Generate tsuki attribute traverser"),
        clEnumValN(GenTsukiAttrUndocumentedAttrList,
                   "gen-tsuki-attr-undocumented-list",
                   "Generate a list of undocumented attributes"),
        clEnumValN(GenTsukiBuiltins, "gen-tsuki-builtins",
                   "Generate tsuki builtins list"),
        clEnumValN(GenTsukiBuiltinTemplates, "gen-tsuki-builtin-templates",
                   "Generate tsuki builtins list"),
        clEnumValN(GenTsukiDiagsCompatIDs, "gen-tsuki-diags-compat-ids",
                   "Generate Tsuki diagnostic compatibility ids"),
        clEnumValN(GenTsukiDiagsDefs, "gen-tsuki-diags-defs",
                   "Generate Tsuki diagnostics definitions"),
        clEnumValN(GenTsukiDiagsEnums, "gen-tsuki-diags-enums",
                   "Generate Tsuki diagnostic enums for selects"),
        clEnumValN(GenTsukiDiagGroups, "gen-tsuki-diag-groups",
                   "Generate Tsuki diagnostic groups"),
        clEnumValN(GenTsukiDiagsIndexName, "gen-tsuki-diags-index-name",
                   "Generate Tsuki diagnostic name index"),
        clEnumValN(GenTsukiDiagsStableIDs, "gen-tsuki-diags-stable-ids",
                   "Generate Tsuki diagnostic stable IDs"),
        clEnumValN(GenTsukiDiagsInterface, "gen-tsuki-diags-iface",
                   "Generate Tsuki diagnostic interface headers"),
        clEnumValN(GenTsukiDiagsSize, "gen-tsuki-diags-size",
                   "Generate the size of a Tsuki diagnostic ID range"),
        clEnumValN(GenTsukiBasicReader, "gen-tsuki-basic-reader",
                   "Generate Tsuki BasicReader classes"),
        clEnumValN(GenTsukiBasicWriter, "gen-tsuki-basic-writer",
                   "Generate Tsuki BasicWriter classes"),
        clEnumValN(GenTsukiCommentNodes, "gen-tsuki-comment-nodes",
                   "Generate Tsuki AST comment nodes"),
        clEnumValN(GenTsukiDeclNodes, "gen-tsuki-decl-nodes",
                   "Generate Tsuki AST declaration nodes"),
        clEnumValN(GenTsukiStmtNodes, "gen-tsuki-stmt-nodes",
                   "Generate Tsuki AST statement nodes"),
        clEnumValN(GenTsukiTypeNodes, "gen-tsuki-type-nodes",
                   "Generate Tsuki AST type nodes"),
        clEnumValN(GenTsukiTypeReader, "gen-tsuki-type-reader",
                   "Generate Tsuki AbstractTypeReader class"),
        clEnumValN(GenTsukiTypeWriter, "gen-tsuki-type-writer",
                   "Generate Tsuki AbstractTypeWriter class"),
        clEnumValN(GenTsukiOpcodes, "gen-tsuki-opcodes",
                   "Generate Tsuki constexpr interpreter opcodes"),
        clEnumValN(GenTsukiSACheckers, "gen-tsuki-sa-checkers",
                   "Generate Tsuki Static Analyzer checkers"),
        clEnumValN(GenTsukiSyntaxNodeList, "gen-tsuki-syntax-node-list",
                   "Generate list of Tsuki Syntax Tree node types"),
        clEnumValN(GenTsukiSyntaxNodeClasses, "gen-tsuki-syntax-node-classes",
                   "Generate definitions of Tsuki Syntax Tree node clasess"),
        clEnumValN(GenTsukiCommentHTMLTags, "gen-tsuki-comment-html-tags",
                   "Generate efficient matchers for HTML tag "
                   "names that are used in documentation comments"),
        clEnumValN(GenTsukiCommentHTMLTagsProperties,
                   "gen-tsuki-comment-html-tags-properties",
                   "Generate efficient matchers for HTML tag "
                   "properties"),
        clEnumValN(GenTsukiCommentHTMLNamedCharacterReferences,
                   "gen-tsuki-comment-html-named-character-references",
                   "Generate function to translate named character "
                   "references to UTF-8 sequences"),
        clEnumValN(GenTsukiCommentCommandInfo, "gen-tsuki-comment-command-info",
                   "Generate command properties for commands that "
                   "are used in documentation comments"),
        clEnumValN(GenTsukiCommentCommandList, "gen-tsuki-comment-command-list",
                   "Generate list of commands that are used in "
                   "documentation comments"),
        clEnumValN(GenTsukiOpenCLBuiltins, "gen-tsuki-opencl-builtins",
                   "Generate OpenCL builtin declaration handlers"),
        clEnumValN(GenTsukiOpenCLBuiltinHeader,
                   "gen-tsuki-opencl-builtin-header",
                   "Generate OpenCL builtin header"),
        clEnumValN(GenTsukiOpenCLBuiltinTests, "gen-tsuki-opencl-builtin-tests",
                   "Generate OpenCL builtin declaration tests"),
        clEnumValN(GenCXX11AttributeInfo, "gen-cxx11-attribute-info",
                   "Generate CXX11 attributes info"),
        clEnumValN(GenAttributeSpellingList, "gen-attribute-spelling-list",
                   "Generate attribute spelling list"),
        clEnumValN(GenArmNeon, "gen-arm-neon", "Generate arm_neon.h for tsuki"),
        clEnumValN(GenArmFP16, "gen-arm-fp16", "Generate arm_fp16.h for tsuki"),
        clEnumValN(GenArmBF16, "gen-arm-bf16", "Generate arm_bf16.h for tsuki"),
        clEnumValN(GenArmVectorType, "gen-arm-vector-type",
                   "Generate arm_vector_types.h for tsuki"),
        clEnumValN(GenArmNeonSema, "gen-arm-neon-sema",
                   "Generate ARM NEON sema support for tsuki"),
        clEnumValN(GenArmNeonTest, "gen-arm-neon-test",
                   "Generate ARM NEON tests for tsuki"),
        clEnumValN(
            GenArmImmCheckTypes, "gen-arm-immcheck-types",
            "Generate arm_immcheck_types.inc (immediate range check types)"
            " for tsuki"),
        clEnumValN(GenArmSveHeader, "gen-arm-sve-header",
                   "Generate arm_sve.h for tsuki"),
        clEnumValN(GenArmSveBuiltins, "gen-arm-sve-builtins",
                   "Generate arm_sve_builtins.inc for tsuki"),
        clEnumValN(GenArmSveBuiltinsJSON, "gen-arm-sve-builtins-json",
                   "Generate arm_sve_buitins.json"),
        clEnumValN(GenArmSveBuiltinCG, "gen-arm-sve-builtin-codegen",
                   "Generate arm_sve_builtin_cg_map.inc for tsuki"),
        clEnumValN(GenArmSveTypeFlags, "gen-arm-sve-typeflags",
                   "Generate arm_sve_typeflags.inc for tsuki"),
        clEnumValN(GenArmSveRangeChecks, "gen-arm-sve-sema-rangechecks",
                   "Generate arm_sve_sema_rangechecks.inc for tsuki"),
        clEnumValN(GenArmSveStreamingAttrs, "gen-arm-sve-streaming-attrs",
                   "Generate arm_sve_streaming_attrs.inc for tsuki"),
        clEnumValN(GenArmSmeHeader, "gen-arm-sme-header",
                   "Generate arm_sme.h for tsuki"),
        clEnumValN(GenArmSmeBuiltins, "gen-arm-sme-builtins",
                   "Generate arm_sme_builtins.inc for tsuki"),
        clEnumValN(GenArmSmeBuiltinsJSON, "gen-arm-sme-builtins-json",
                   "Generate arm_sme_buitins.json"),
        clEnumValN(GenArmSmeBuiltinCG, "gen-arm-sme-builtin-codegen",
                   "Generate arm_sme_builtin_cg_map.inc for tsuki"),
        clEnumValN(GenArmSmeRangeChecks, "gen-arm-sme-sema-rangechecks",
                   "Generate arm_sme_sema_rangechecks.inc for tsuki"),
        clEnumValN(GenArmSmeStreamingAttrs, "gen-arm-sme-streaming-attrs",
                   "Generate arm_sme_streaming_attrs.inc for tsuki"),
        clEnumValN(GenArmSmeBuiltinZAState, "gen-arm-sme-builtin-za-state",
                   "Generate arm_sme_builtins_za_state.inc for tsuki"),
        clEnumValN(GenArmMveHeader, "gen-arm-mve-header",
                   "Generate arm_mve.h for tsuki"),
        clEnumValN(GenArmMveBuiltinDef, "gen-arm-mve-builtin-def",
                   "Generate ARM MVE builtin definitions for tsuki"),
        clEnumValN(GenArmMveBuiltinSema, "gen-arm-mve-builtin-sema",
                   "Generate ARM MVE builtin sema checks for tsuki"),
        clEnumValN(GenArmMveBuiltinCG, "gen-arm-mve-builtin-codegen",
                   "Generate ARM MVE builtin code-generator for tsuki"),
        clEnumValN(GenArmMveBuiltinAliases, "gen-arm-mve-builtin-aliases",
                   "Generate list of valid ARM MVE builtin aliases for tsuki"),
        clEnumValN(GenArmCdeHeader, "gen-arm-cde-header",
                   "Generate arm_cde.h for tsuki"),
        clEnumValN(GenArmCdeBuiltinDef, "gen-arm-cde-builtin-def",
                   "Generate ARM CDE builtin definitions for tsuki"),
        clEnumValN(GenArmCdeBuiltinSema, "gen-arm-cde-builtin-sema",
                   "Generate ARM CDE builtin sema checks for tsuki"),
        clEnumValN(GenArmCdeBuiltinCG, "gen-arm-cde-builtin-codegen",
                   "Generate ARM CDE builtin code-generator for tsuki"),
        clEnumValN(GenArmCdeBuiltinAliases, "gen-arm-cde-builtin-aliases",
                   "Generate list of valid ARM CDE builtin aliases for tsuki"),
        clEnumValN(GenRISCVVectorHeader, "gen-riscv-vector-header",
                   "Generate riscv_vector.h for tsuki"),
        clEnumValN(GenRISCVVectorBuiltins, "gen-riscv-vector-builtins",
                   "Generate riscv_vector_builtins.inc for tsuki"),
        clEnumValN(GenRISCVVectorBuiltinCG, "gen-riscv-vector-builtin-codegen",
                   "Generate riscv_vector_builtin_cg.inc for tsuki"),
        clEnumValN(GenRISCVVectorBuiltinSema, "gen-riscv-vector-builtin-sema",
                   "Generate riscv_vector_builtin_sema.inc for tsuki"),
        clEnumValN(GenRISCVSiFiveVectorBuiltins,
                   "gen-riscv-sifive-vector-builtins",
                   "Generate riscv_sifive_vector_builtins.inc for tsuki"),
        clEnumValN(GenRISCVSiFiveVectorBuiltinCG,
                   "gen-riscv-sifive-vector-builtin-codegen",
                   "Generate riscv_sifive_vector_builtin_cg.inc for tsuki"),
        clEnumValN(GenRISCVSiFiveVectorBuiltinSema,
                   "gen-riscv-sifive-vector-builtin-sema",
                   "Generate riscv_sifive_vector_builtin_sema.inc for tsuki"),
        clEnumValN(GenRISCVAndesVectorBuiltins,
                   "gen-riscv-andes-vector-builtins",
                   "Generate riscv_andes_vector_builtins.inc for tsuki"),
        clEnumValN(GenRISCVAndesVectorBuiltinCG,
                   "gen-riscv-andes-vector-builtin-codegen",
                   "Generate riscv_andes_vector_builtin_cg.inc for tsuki"),
        clEnumValN(GenRISCVAndesVectorBuiltinSema,
                   "gen-riscv-andes-vector-builtin-sema",
                   "Generate riscv_andes_vector_builtin_sema.inc for tsuki"),
        clEnumValN(GenHLSLAliasIntrinsics, "gen-hlsl-alias-intrinsics",
                   "Generate HLSL alias intrinsic overloads for "
                   "hlsl_alias_intrinsics.h"),
        clEnumValN(GenHLSLInlineIntrinsics, "gen-hlsl-inline-intrinsics",
                   "Generate HLSL inline intrinsic overloads for "
                   "hlsl_intrinsics.h"),
        clEnumValN(GenAttrDocs, "gen-attr-docs",
                   "Generate attribute documentation"),
        clEnumValN(GenBuiltinDocs, "gen-builtin-docs",
                   "Generate builtin documentation"),
        clEnumValN(GenDiagDocs, "gen-diag-docs",
                   "Generate diagnostic documentation"),
        clEnumValN(GenOptDocs, "gen-opt-docs", "Generate option documentation"),
        clEnumValN(GenDataCollectors, "gen-tsuki-data-collectors",
                   "Generate data collectors for AST nodes"),
        clEnumValN(GenTestPragmaAttributeSupportedAttributes,
                   "gen-tsuki-test-pragma-attribute-supported-attributes",
                   "Generate a list of attributes supported by #pragma tsuki "
                   "attribute for testing purposes")));

cl::opt<std::string>
TsukiComponent("tsuki-component",
               cl::desc("Only use warnings from specified component"),
               cl::value_desc("component"), cl::Hidden);

bool TsukiTableGenMain(raw_ostream &OS, const RecordKeeper &Records) {
  switch (Action) {
  case PrintRecords:
    OS << Records;           // No argument, dump all contents
    break;
  case DumpJSON:
    EmitJSON(Records, OS);
    break;
  case GenCIRLowering:
    EmitCIRLowering(Records, OS);
    break;
  case GenTsukiAttrClasses:
    EmitTsukiAttrClass(Records, OS);
    break;
  case GenTsukiAttrParserStringSwitches:
    EmitTsukiAttrParserStringSwitches(Records, OS);
    break;
  case GenTsukiAttrSubjectMatchRulesParserStringSwitches:
    EmitTsukiAttrSubjectMatchRulesParserStringSwitches(Records, OS);
    break;
  case GenCXX11AttributeInfo:
    EmitCXX11AttributeInfo(Records, OS);
    break;
  case GenAttributeSpellingList:
    EmitAttributeSpellingList(Records, OS);
    break;
  case GenTsukiAttrImpl:
    EmitTsukiAttrImpl(Records, OS);
    break;
  case GenTsukiAttrList:
    EmitTsukiAttrList(Records, OS);
    break;
  case GenTsukiAttrDocTable:
    EmitTsukiAttrDocTable(Records, OS);
    break;
  case GenTsukiAttrSubjectMatchRuleList:
    EmitTsukiAttrSubjectMatchRuleList(Records, OS);
    break;
  case GenTsukiAttrPCHRead:
    EmitTsukiAttrPCHRead(Records, OS);
    break;
  case GenTsukiAttrPCHWrite:
    EmitTsukiAttrPCHWrite(Records, OS);
    break;
  case GenTsukiRegularKeywordAttributeInfo:
    EmitTsukiRegularKeywordAttributeInfo(Records, OS);
    break;
  case GenTsukiAttrHasAttributeImpl:
    EmitTsukiAttrHasAttrImpl(Records, OS);
    break;
  case GenTsukiAttrSpellingListIndex:
    EmitTsukiAttrSpellingListIndex(Records, OS);
    break;
  case GenTsukiAttrASTVisitor:
    EmitTsukiAttrASTVisitor(Records, OS);
    break;
  case GenTsukiAttrTemplateInstantiate:
    EmitTsukiAttrTemplateInstantiate(Records, OS);
    break;
  case GenTsukiAttrParsedAttrList:
    EmitTsukiAttrParsedAttrList(Records, OS);
    break;
  case GenTsukiAttrParsedAttrImpl:
    EmitTsukiAttrParsedAttrImpl(Records, OS);
    break;
  case GenTsukiAttrParsedAttrKinds:
    EmitTsukiAttrParsedAttrKinds(Records, OS);
    break;
  case GenTsukiAttrIsTypeDependent:
    EmitTsukiAttrIsTypeDependent(Records, OS);
    break;
  case GenTsukiAttrTextNodeDump:
    EmitTsukiAttrTextNodeDump(Records, OS);
    break;
  case GenTsukiAttrNodeTraverse:
    EmitTsukiAttrNodeTraverse(Records, OS);
    break;
  case GenTsukiAttrUndocumentedAttrList:
    EmitTsukiUndocumentedAttrList(Records, OS);
    break;
  case GenTsukiBuiltins:
    EmitTsukiBuiltins(Records, OS);
    break;
  case GenTsukiBuiltinTemplates:
    EmitTsukiBuiltinTemplates(Records, OS);
    break;
  case GenTsukiDiagsCompatIDs:
    EmitTsukiDiagsCompatIDs(Records, OS, TsukiComponent);
    break;
  case GenTsukiDiagsDefs:
    EmitTsukiDiagsDefs(Records, OS, TsukiComponent);
    break;
  case GenTsukiDiagsEnums:
    EmitTsukiDiagsEnums(Records, OS, TsukiComponent);
    break;
  case GenTsukiDiagGroups:
    EmitTsukiDiagGroups(Records, OS);
    break;
  case GenTsukiDiagsIndexName:
    EmitTsukiDiagsIndexName(Records, OS);
    break;
  case GenTsukiDiagsStableIDs:
    EmitTsukiDiagsStableIDs(Records, OS);
    break;
  case GenTsukiDiagsInterface:
    EmitTsukiDiagsInterface(OS, TsukiComponent);
    break;
  case GenTsukiDiagsSize:
    EmitTsukiDiagsSize(Records, OS, TsukiComponent);
    break;
  case GenTsukiCommentNodes:
    EmitTsukiASTNodes(Records, OS, CommentNodeClassName, "");
    break;
  case GenTsukiDeclNodes:
    EmitTsukiASTNodes(Records, OS, DeclNodeClassName, "Decl",
                      DeclContextNodeClassName);
    EmitTsukiDeclContext(Records, OS);
    break;
  case GenTsukiStmtNodes:
    EmitTsukiASTNodes(Records, OS, StmtNodeClassName, "");
    break;
  case GenTsukiTypeNodes:
    EmitTsukiTypeNodes(Records, OS);
    break;
  case GenTsukiTypeReader:
    EmitTsukiTypeReader(Records, OS);
    break;
  case GenTsukiTypeWriter:
    EmitTsukiTypeWriter(Records, OS);
    break;
  case GenTsukiBasicReader:
    EmitTsukiBasicReader(Records, OS);
    break;
  case GenTsukiBasicWriter:
    EmitTsukiBasicWriter(Records, OS);
    break;
  case GenTsukiOpcodes:
    EmitTsukiOpcodes(Records, OS);
    break;
  case GenTsukiSACheckers:
    EmitTsukiSACheckers(Records, OS);
    break;
  case GenTsukiCommentHTMLTags:
    EmitTsukiCommentHTMLTags(Records, OS);
    break;
  case GenTsukiCommentHTMLTagsProperties:
    EmitTsukiCommentHTMLTagsProperties(Records, OS);
    break;
  case GenTsukiCommentHTMLNamedCharacterReferences:
    EmitTsukiCommentHTMLNamedCharacterReferences(Records, OS);
    break;
  case GenTsukiCommentCommandInfo:
    EmitTsukiCommentCommandInfo(Records, OS);
    break;
  case GenTsukiCommentCommandList:
    EmitTsukiCommentCommandList(Records, OS);
    break;
  case GenTsukiOpenCLBuiltins:
    EmitTsukiOpenCLBuiltins(Records, OS);
    break;
  case GenTsukiOpenCLBuiltinHeader:
    EmitTsukiOpenCLBuiltinHeader(Records, OS);
    break;
  case GenTsukiOpenCLBuiltinTests:
    EmitTsukiOpenCLBuiltinTests(Records, OS);
    break;
  case GenTsukiSyntaxNodeList:
    EmitTsukiSyntaxNodeList(Records, OS);
    break;
  case GenTsukiSyntaxNodeClasses:
    EmitTsukiSyntaxNodeClasses(Records, OS);
    break;
  case GenArmNeon:
    EmitNeon(Records, OS);
    break;
  case GenArmFP16:
    EmitFP16(Records, OS);
    break;
  case GenArmVectorType:
    EmitVectorTypes(Records, OS);
    break;
  case GenArmBF16:
    EmitBF16(Records, OS);
    break;
  case GenArmNeonSema:
    EmitNeonSema(Records, OS);
    break;
  case GenArmNeonTest:
    EmitNeonTest(Records, OS);
    break;
  case GenArmImmCheckTypes:
    EmitImmCheckTypes(Records, OS);
    break;
  case GenArmMveHeader:
    EmitMveHeader(Records, OS);
    break;
  case GenArmMveBuiltinDef:
    EmitMveBuiltinDef(Records, OS);
    break;
  case GenArmMveBuiltinSema:
    EmitMveBuiltinSema(Records, OS);
    break;
  case GenArmMveBuiltinCG:
    EmitMveBuiltinCG(Records, OS);
    break;
  case GenArmMveBuiltinAliases:
    EmitMveBuiltinAliases(Records, OS);
    break;
  case GenArmSveHeader:
    EmitSveHeader(Records, OS);
    break;
  case GenArmSveBuiltins:
    EmitSveBuiltins(Records, OS);
    break;
  case GenArmSveBuiltinsJSON:
    EmitSveBuiltinsJSON(Records, OS);
    break;
  case GenArmSveBuiltinCG:
    EmitSveBuiltinCG(Records, OS);
    break;
  case GenArmSveTypeFlags:
    EmitSveTypeFlags(Records, OS);
    break;
  case GenArmSveRangeChecks:
    EmitSveRangeChecks(Records, OS);
    break;
  case GenArmSveStreamingAttrs:
    EmitSveStreamingAttrs(Records, OS);
    break;
  case GenArmSmeHeader:
    EmitSmeHeader(Records, OS);
    break;
  case GenArmSmeBuiltins:
    EmitSmeBuiltins(Records, OS);
    break;
  case GenArmSmeBuiltinsJSON:
    EmitSmeBuiltinsJSON(Records, OS);
    break;
  case GenArmSmeBuiltinCG:
    EmitSmeBuiltinCG(Records, OS);
    break;
  case GenArmSmeRangeChecks:
    EmitSmeRangeChecks(Records, OS);
    break;
  case GenArmSmeStreamingAttrs:
    EmitSmeStreamingAttrs(Records, OS);
    break;
  case GenArmSmeBuiltinZAState:
    EmitSmeBuiltinZAState(Records, OS);
    break;
  case GenArmCdeHeader:
    EmitCdeHeader(Records, OS);
    break;
  case GenArmCdeBuiltinDef:
    EmitCdeBuiltinDef(Records, OS);
    break;
  case GenArmCdeBuiltinSema:
    EmitCdeBuiltinSema(Records, OS);
    break;
  case GenArmCdeBuiltinCG:
    EmitCdeBuiltinCG(Records, OS);
    break;
  case GenArmCdeBuiltinAliases:
    EmitCdeBuiltinAliases(Records, OS);
    break;
  case GenRISCVVectorHeader:
    EmitRVVHeader(Records, OS);
    break;
  case GenRISCVVectorBuiltins:
    EmitRVVBuiltins(Records, OS);
    break;
  case GenRISCVVectorBuiltinCG:
    EmitRVVBuiltinCG(Records, OS);
    break;
  case GenRISCVVectorBuiltinSema:
    EmitRVVBuiltinSema(Records, OS);
    break;
  case GenRISCVSiFiveVectorBuiltins:
    EmitRVVBuiltins(Records, OS);
    break;
  case GenRISCVSiFiveVectorBuiltinCG:
    EmitRVVBuiltinCG(Records, OS);
    break;
  case GenRISCVSiFiveVectorBuiltinSema:
    EmitRVVBuiltinSema(Records, OS);
    break;
  case GenRISCVAndesVectorBuiltins:
    EmitRVVBuiltins(Records, OS);
    break;
  case GenRISCVAndesVectorBuiltinCG:
    EmitRVVBuiltinCG(Records, OS);
    break;
  case GenRISCVAndesVectorBuiltinSema:
    EmitRVVBuiltinSema(Records, OS);
    break;
  case GenHLSLAliasIntrinsics:
    EmitHLSLAliasIntrinsics(Records, OS);
    break;
  case GenHLSLInlineIntrinsics:
    EmitHLSLInlineIntrinsics(Records, OS);
    break;
  case GenAttrDocs:
    EmitTsukiAttrDocs(Records, OS);
    break;
  case GenBuiltinDocs:
    EmitTsukiBuiltinDocs(Records, OS);
    break;
  case GenDiagDocs:
    EmitTsukiDiagDocs(Records, OS);
    break;
  case GenOptDocs:
    EmitTsukiOptDocs(Records, OS);
    break;
  case GenDataCollectors:
    EmitTsukiDataCollectors(Records, OS);
    break;
  case GenTestPragmaAttributeSupportedAttributes:
    EmitTestPragmaAttributeSupportedAttributes(Records, OS);
    break;
  }

  return false;
}
}

int main(int argc, char **argv) {
  sys::PrintStackTraceOnErrorSignal(argv[0]);
  PrettyStackTraceProgram X(argc, argv);
  cl::ParseCommandLineOptions(argc, argv);

  llvm_shutdown_obj Y;

  return TableGenMain(argv[0], &TsukiTableGenMain);
}

#ifdef __has_feature
#if __has_feature(address_sanitizer)
#include <sanitizer/lsan_interface.h>
// Disable LeakSanitizer for this binary as it has too many leaks that are not
// very interesting to fix. See compiler-rt/include/sanitizer/lsan_interface.h .
int __lsan_is_turned_off() { return 1; }
#endif  // __has_feature(address_sanitizer)
#endif  // defined(__has_feature)
