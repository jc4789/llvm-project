//===- TableGenBackends.h - Declarations for Tsuki TableGen Backends ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file contains the declarations for all of the Tsuki TableGen
// backends. A "TableGen backend" is just a function. See
// "$LLVM_ROOT/utils/TableGen/TableGenBackends.h" for more info.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_UTILS_TABLEGEN_TABLEGENBACKENDS_H
#define LLVM_TSUKI_UTILS_TABLEGEN_TABLEGENBACKENDS_H

#include <string>

namespace llvm {
class raw_ostream;
class RecordKeeper;
} // namespace llvm

namespace tsuki {

void EmitCIRLowering(const llvm::RecordKeeper &RK, llvm::raw_ostream &OS);
void EmitTsukiDeclContext(const llvm::RecordKeeper &RK, llvm::raw_ostream &OS);
/**
  @param PriorizeIfSubclassOf These classes should be prioritized in the output.
  This is useful to force enum generation/jump tables/lookup tables to be more
  compact in both size and surrounding code in hot functions. An example use is
  in Decl for classes that inherit from DeclContext, for functions like
  castFromDeclContext.
  */
void EmitTsukiASTNodes(const llvm::RecordKeeper &RK, llvm::raw_ostream &OS,
                       const std::string &N, const std::string &S,
                       std::string_view PriorizeIfSubclassOf = "");
void EmitTsukiBasicReader(const llvm::RecordKeeper &Records,
                          llvm::raw_ostream &OS);
void EmitTsukiBasicWriter(const llvm::RecordKeeper &Records,
                          llvm::raw_ostream &OS);
void EmitTsukiTypeNodes(const llvm::RecordKeeper &Records,
                        llvm::raw_ostream &OS);
void EmitTsukiTypeReader(const llvm::RecordKeeper &Records,
                         llvm::raw_ostream &OS);
void EmitTsukiTypeWriter(const llvm::RecordKeeper &Records,
                         llvm::raw_ostream &OS);
void EmitTsukiAttrParserStringSwitches(const llvm::RecordKeeper &Records,
                                       llvm::raw_ostream &OS);
void EmitTsukiAttrSubjectMatchRulesParserStringSwitches(
    const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitCXX11AttributeInfo(const llvm::RecordKeeper &Records,
                            llvm::raw_ostream &OS);
void EmitAttributeSpellingList(const llvm::RecordKeeper &Records,
                               llvm::raw_ostream &OS);
void EmitTsukiAttrClass(const llvm::RecordKeeper &Records,
                        llvm::raw_ostream &OS);
void EmitTsukiAttrImpl(const llvm::RecordKeeper &Records,
                       llvm::raw_ostream &OS);
void EmitTsukiAttrList(const llvm::RecordKeeper &Records,
                       llvm::raw_ostream &OS);
void EmitTsukiAttrSubjectMatchRuleList(const llvm::RecordKeeper &Records,
                                       llvm::raw_ostream &OS);
void EmitTsukiAttrPCHRead(const llvm::RecordKeeper &Records,
                          llvm::raw_ostream &OS);
void EmitTsukiAttrPCHWrite(const llvm::RecordKeeper &Records,
                           llvm::raw_ostream &OS);
void EmitTsukiRegularKeywordAttributeInfo(const llvm::RecordKeeper &Records,
                                          llvm::raw_ostream &OS);
void EmitTsukiAttrHasAttrImpl(const llvm::RecordKeeper &Records,
                              llvm::raw_ostream &OS);
void EmitTsukiAttrSpellingListIndex(const llvm::RecordKeeper &Records,
                                    llvm::raw_ostream &OS);
void EmitTsukiAttrASTVisitor(const llvm::RecordKeeper &Records,
                             llvm::raw_ostream &OS);
void EmitTsukiAttrTemplateInstantiate(const llvm::RecordKeeper &Records,
                                      llvm::raw_ostream &OS);
void EmitTsukiAttrParsedAttrList(const llvm::RecordKeeper &Records,
                                 llvm::raw_ostream &OS);
void EmitTsukiAttrParsedAttrImpl(const llvm::RecordKeeper &Records,
                                 llvm::raw_ostream &OS);
void EmitTsukiAttrParsedAttrKinds(const llvm::RecordKeeper &Records,
                                  llvm::raw_ostream &OS);
void EmitTsukiAttrIsTypeDependent(const llvm::RecordKeeper &Records,
                                  llvm::raw_ostream &OS);
void EmitTsukiAttrTextNodeDump(const llvm::RecordKeeper &Records,
                               llvm::raw_ostream &OS);
void EmitTsukiAttrNodeTraverse(const llvm::RecordKeeper &Records,
                               llvm::raw_ostream &OS);
void EmitTsukiUndocumentedAttrList(const llvm::RecordKeeper &Records,
                                   llvm::raw_ostream &OS);
void EmitTsukiAttrDocTable(const llvm::RecordKeeper &Records,
                           llvm::raw_ostream &OS);

void EmitTsukiBuiltins(const llvm::RecordKeeper &Records,
                       llvm::raw_ostream &OS);
void EmitTsukiBuiltinDocs(const llvm::RecordKeeper &Records,
                          llvm::raw_ostream &OS);
void EmitTsukiBuiltinTemplates(const llvm::RecordKeeper &Records,
                               llvm::raw_ostream &OS);

void EmitTsukiDiagsCompatIDs(const llvm::RecordKeeper &Records,
                             llvm::raw_ostream &OS,
                             const std::string &Component);
void EmitTsukiDiagsDefs(const llvm::RecordKeeper &Records,
                        llvm::raw_ostream &OS, const std::string &Component);
void EmitTsukiDiagsEnums(const llvm::RecordKeeper &Records,
                         llvm::raw_ostream &OS, const std::string &Component);
void EmitTsukiDiagGroups(const llvm::RecordKeeper &Records,
                         llvm::raw_ostream &OS);
void EmitTsukiDiagsIndexName(const llvm::RecordKeeper &Records,
                             llvm::raw_ostream &OS);
void EmitTsukiDiagsStableIDs(const llvm::RecordKeeper &Records,
                             llvm::raw_ostream &OS);
void EmitTsukiDiagsInterface(llvm::raw_ostream &OS,
                             const std::string &Component);
void EmitTsukiDiagsSize(const llvm::RecordKeeper &Records,
                        llvm::raw_ostream &OS, const std::string &Component);

void EmitTsukiSACheckers(const llvm::RecordKeeper &Records,
                         llvm::raw_ostream &OS);

void EmitTsukiCommentHTMLTags(const llvm::RecordKeeper &Records,
                              llvm::raw_ostream &OS);
void EmitTsukiCommentHTMLTagsProperties(const llvm::RecordKeeper &Records,
                                        llvm::raw_ostream &OS);
void EmitTsukiCommentHTMLNamedCharacterReferences(
    const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);

void EmitTsukiCommentCommandInfo(const llvm::RecordKeeper &Records,
                                 llvm::raw_ostream &OS);
void EmitTsukiCommentCommandList(const llvm::RecordKeeper &Records,
                                 llvm::raw_ostream &OS);
void EmitTsukiOpcodes(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);

void EmitTsukiSyntaxNodeList(const llvm::RecordKeeper &Records,
                             llvm::raw_ostream &OS);
void EmitTsukiSyntaxNodeClasses(const llvm::RecordKeeper &Records,
                                llvm::raw_ostream &OS);

void EmitNeon(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitFP16(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitBF16(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitNeonSema(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitVectorTypes(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitNeonTest(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);

void EmitImmCheckTypes(const llvm::RecordKeeper &Records,
                       llvm::raw_ostream &OS);
void EmitSveHeader(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitSveBuiltins(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitSveBuiltinsJSON(const llvm::RecordKeeper &Records,
                         llvm::raw_ostream &OS);
void EmitSveBuiltinCG(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitSveTypeFlags(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitSveRangeChecks(const llvm::RecordKeeper &Records,
                        llvm::raw_ostream &OS);
void EmitSveStreamingAttrs(const llvm::RecordKeeper &Records,
                           llvm::raw_ostream &OS);

void EmitSmeHeader(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitSmeBuiltins(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitSmeBuiltinsJSON(const llvm::RecordKeeper &Records,
                         llvm::raw_ostream &OS);
void EmitSmeBuiltinCG(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitSmeRangeChecks(const llvm::RecordKeeper &Records,
                        llvm::raw_ostream &OS);
void EmitSmeStreamingAttrs(const llvm::RecordKeeper &Records,
                           llvm::raw_ostream &OS);
void EmitSmeBuiltinZAState(const llvm::RecordKeeper &Records,
                           llvm::raw_ostream &OS);

void EmitMveHeader(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitMveBuiltinDef(const llvm::RecordKeeper &Records,
                       llvm::raw_ostream &OS);
void EmitMveBuiltinSema(const llvm::RecordKeeper &Records,
                        llvm::raw_ostream &OS);
void EmitMveBuiltinCG(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitMveBuiltinAliases(const llvm::RecordKeeper &Records,
                           llvm::raw_ostream &OS);

void EmitRVVHeader(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitRVVBuiltins(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitRVVBuiltinCG(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitRVVBuiltinSema(const llvm::RecordKeeper &Records,
                        llvm::raw_ostream &OS);

void EmitCdeHeader(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitCdeBuiltinDef(const llvm::RecordKeeper &Records,
                       llvm::raw_ostream &OS);
void EmitCdeBuiltinSema(const llvm::RecordKeeper &Records,
                        llvm::raw_ostream &OS);
void EmitCdeBuiltinCG(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);
void EmitCdeBuiltinAliases(const llvm::RecordKeeper &Records,
                           llvm::raw_ostream &OS);

void EmitHLSLAliasIntrinsics(const llvm::RecordKeeper &Records,
                             llvm::raw_ostream &OS);
void EmitHLSLInlineIntrinsics(const llvm::RecordKeeper &Records,
                              llvm::raw_ostream &OS);

void EmitTsukiAttrDocs(const llvm::RecordKeeper &Records,
                       llvm::raw_ostream &OS);
void EmitTsukiDiagDocs(const llvm::RecordKeeper &Records,
                       llvm::raw_ostream &OS);
void EmitTsukiOptDocs(const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);

void EmitTsukiOpenCLBuiltins(const llvm::RecordKeeper &Records,
                             llvm::raw_ostream &OS);
void EmitTsukiOpenCLBuiltinHeader(const llvm::RecordKeeper &Records,
                                  llvm::raw_ostream &OS);
void EmitTsukiOpenCLBuiltinTests(const llvm::RecordKeeper &Records,
                                 llvm::raw_ostream &OS);

void EmitTsukiDataCollectors(const llvm::RecordKeeper &Records,
                             llvm::raw_ostream &OS);

void EmitTestPragmaAttributeSupportedAttributes(
    const llvm::RecordKeeper &Records, llvm::raw_ostream &OS);

} // end namespace tsuki

#endif
