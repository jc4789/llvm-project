//===-- TestTsukiASTImporter.cpp ------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "gtest/gtest.h"

#include "Plugins/ExpressionParser/Tsuki/TsukiASTImporter.h"
#include "Plugins/ExpressionParser/Tsuki/TsukiASTMetadata.h"
#include "Plugins/ExpressionParser/Tsuki/TsukiUtil.h"
#include "Plugins/SymbolFile/DWARF/DWARFASTParserTsuki.h"
#include "Plugins/TypeSystem/Tsuki/TypeSystemTsuki.h"
#include "TestingSupport/SubsystemRAII.h"
#include "TestingSupport/Symbol/TsukiTestUtils.h"
#include "lldb/Core/Declaration.h"
#include "lldb/Host/FileSystem.h"
#include "lldb/Host/HostInfo.h"
#include "tsuki/AST/DeclCXX.h"

using namespace tsuki;
using namespace lldb;
using namespace lldb_private;

class TestTsukiASTImporter : public testing::Test {
public:
  SubsystemRAII<FileSystem, HostInfo> subsystems;
};

TEST_F(TestTsukiASTImporter, CanImportInvalidType) {
  TsukiASTImporter importer;
  EXPECT_FALSE(importer.CanImport(CompilerType()));
}

TEST_F(TestTsukiASTImporter, ImportInvalidType) {
  TsukiASTImporter importer;
  EXPECT_FALSE(importer.Import(CompilerType()));
}

TEST_F(TestTsukiASTImporter, CopyDeclTagDecl) {
  // Tests that the TsukiASTImporter::CopyDecl can copy TagDecls.
  tsuki_utils::SourceASTWithRecord source;

  auto holder =
      std::make_unique<tsuki_utils::TypeSystemTsukiHolder>("target ast");
  auto *target_ast = holder->GetAST();

  TsukiASTImporter importer;
  tsuki::Decl *imported =
      importer.CopyDecl(&target_ast->getASTContext(), source.record_decl);
  ASSERT_NE(nullptr, imported);

  // Check that we got the correct decl by just comparing their qualified name.
  tsuki::TagDecl *imported_tag_decl = llvm::cast<tsuki::TagDecl>(imported);
  EXPECT_EQ(source.record_decl->getQualifiedNameAsString(),
            imported_tag_decl->getQualifiedNameAsString());
  // We did a minimal import of the tag decl.
  EXPECT_TRUE(imported_tag_decl->hasExternalLexicalStorage());

  // Check that origin was set for the imported declaration.
  TsukiASTImporter::DeclOrigin origin = importer.GetDeclOrigin(imported);
  EXPECT_TRUE(origin.Valid());
  EXPECT_EQ(origin.ctx, &source.ast->getASTContext());
  EXPECT_EQ(origin.decl, source.record_decl);
}

TEST_F(TestTsukiASTImporter, CopyTypeTagDecl) {
  // Tests that the TsukiASTImporter::CopyType can copy TagDecls types.
  tsuki_utils::SourceASTWithRecord source;

  auto holder =
      std::make_unique<tsuki_utils::TypeSystemTsukiHolder>("target ast");
  auto *target_ast = holder->GetAST();

  TsukiASTImporter importer;
  CompilerType imported = importer.CopyType(*target_ast, source.record_type);
  ASSERT_TRUE(imported.IsValid());

  // Check that we got the correct decl by just comparing their qualified name.
  tsuki::TagDecl *imported_tag_decl = TsukiUtil::GetAsTagDecl(imported);
  EXPECT_EQ(source.record_decl->getQualifiedNameAsString(),
            imported_tag_decl->getQualifiedNameAsString());
  // We did a minimal import of the tag decl.
  EXPECT_TRUE(imported_tag_decl->hasExternalLexicalStorage());

  // Check that origin was set for the imported declaration.
  TsukiASTImporter::DeclOrigin origin =
      importer.GetDeclOrigin(imported_tag_decl);
  EXPECT_TRUE(origin.Valid());
  EXPECT_EQ(origin.ctx, &source.ast->getASTContext());
  EXPECT_EQ(origin.decl, source.record_decl);
}

TEST_F(TestTsukiASTImporter, CompleteFwdDeclWithOtherOrigin) {
  // Create an AST with a full type that is defined.
  tsuki_utils::SourceASTWithRecord source_with_definition;

  // Create an AST with a type thst is only a forward declaration with the
  // same name as the one in the other source.
  auto holder =
      std::make_unique<tsuki_utils::TypeSystemTsukiHolder>("ast");
  auto *fwd_decl_source = holder->GetAST();
  CompilerType fwd_decl_type = tsuki_utils::createRecord(
      *fwd_decl_source, source_with_definition.record_decl->getName());

  // Create a target and import the forward decl.
  auto target_holder =
      std::make_unique<tsuki_utils::TypeSystemTsukiHolder>("target ast");
  auto *target = target_holder->GetAST();
  TsukiASTImporter importer;
  CompilerType imported = importer.CopyType(*target, fwd_decl_type);
  ASSERT_TRUE(imported.IsValid());
  EXPECT_FALSE(imported.IsDefined());

  // Now complete the forward decl with the definition from the other source.
  // This should define the decl and give it the fields of the other origin.
  tsuki::TagDecl *imported_tag_decl = TsukiUtil::GetAsTagDecl(imported);
  importer.CompleteTagDeclWithOrigin(imported_tag_decl,
                                     source_with_definition.record_decl);
  ASSERT_TRUE(imported.IsValid());
  EXPECT_TRUE(imported.IsDefined());
  EXPECT_EQ(1U, imported.GetNumFields());
}

TEST_F(TestTsukiASTImporter, DeportDeclTagDecl) {
  // Tests that the TsukiASTImporter::DeportDecl completely copies TagDecls.
  tsuki_utils::SourceASTWithRecord source;

  auto holder =
      std::make_unique<tsuki_utils::TypeSystemTsukiHolder>("target ast");
  auto *target_ast = holder->GetAST();

  TsukiASTImporter importer;
  tsuki::Decl *imported =
      importer.DeportDecl(&target_ast->getASTContext(), source.record_decl);
  ASSERT_NE(nullptr, imported);

  // Check that we got the correct decl by just comparing their qualified name.
  tsuki::TagDecl *imported_tag_decl = llvm::cast<tsuki::TagDecl>(imported);
  EXPECT_EQ(source.record_decl->getQualifiedNameAsString(),
            imported_tag_decl->getQualifiedNameAsString());
  // The record should be completed as we deported it.
  EXPECT_FALSE(imported_tag_decl->hasExternalLexicalStorage());

  // Deporting doesn't update the origin map.
  EXPECT_FALSE(importer.GetDeclOrigin(imported_tag_decl).Valid());
}

TEST_F(TestTsukiASTImporter, DeportTypeTagDecl) {
  // Tests that the TsukiASTImporter::CopyType can deport TagDecl types.
  tsuki_utils::SourceASTWithRecord source;

  auto holder =
      std::make_unique<tsuki_utils::TypeSystemTsukiHolder>("target ast");
  auto *target_ast = holder->GetAST();

  TsukiASTImporter importer;
  CompilerType imported = importer.DeportType(*target_ast, source.record_type);
  ASSERT_TRUE(imported.IsValid());

  // Check that we got the correct decl by just comparing their qualified name.
  tsuki::TagDecl *imported_tag_decl = TsukiUtil::GetAsTagDecl(imported);
  EXPECT_EQ(source.record_decl->getQualifiedNameAsString(),
            imported_tag_decl->getQualifiedNameAsString());
  // The record should be completed as we deported it.
  EXPECT_FALSE(imported_tag_decl->hasExternalLexicalStorage());

  // Deporting doesn't update the origin map.
  EXPECT_FALSE(importer.GetDeclOrigin(imported_tag_decl).Valid());
}

TEST_F(TestTsukiASTImporter, MetadataPropagation) {
  // Tests that AST metadata is propagated when copying declarations.

  tsuki_utils::SourceASTWithRecord source;

  const lldb::user_id_t metadata = 123456;
  source.ast->SetMetadataAsUserID(source.record_decl, metadata);

  auto holder =
      std::make_unique<tsuki_utils::TypeSystemTsukiHolder>("target ast");
  auto *target_ast = holder->GetAST();

  TsukiASTImporter importer;
  tsuki::Decl *imported =
      importer.CopyDecl(&target_ast->getASTContext(), source.record_decl);
  ASSERT_NE(nullptr, imported);

  // Check that we got the same Metadata.
  ASSERT_NE(std::nullopt, importer.GetDeclMetadata(imported));
  EXPECT_EQ(metadata, importer.GetDeclMetadata(imported)->GetUserID());
}

TEST_F(TestTsukiASTImporter, MetadataPropagationIndirectImport) {
  // Tests that AST metadata is propagated when copying declarations when
  // importing one declaration into a temporary context and then to the
  // actual destination context.

  tsuki_utils::SourceASTWithRecord source;

  const lldb::user_id_t metadata = 123456;
  source.ast->SetMetadataAsUserID(source.record_decl, metadata);

  auto tmp_holder =
      std::make_unique<tsuki_utils::TypeSystemTsukiHolder>("tmp ast");
  auto *temporary_ast = tmp_holder->GetAST();

  TsukiASTImporter importer;
  tsuki::Decl *temporary_imported =
      importer.CopyDecl(&temporary_ast->getASTContext(), source.record_decl);
  ASSERT_NE(nullptr, temporary_imported);

  auto holder =
      std::make_unique<tsuki_utils::TypeSystemTsukiHolder>("target ast");
  auto *target_ast = holder->GetAST();
  tsuki::Decl *imported =
      importer.CopyDecl(&target_ast->getASTContext(), temporary_imported);
  ASSERT_NE(nullptr, imported);

  // Check that we got the same Metadata.
  ASSERT_NE(std::nullopt, importer.GetDeclMetadata(imported));
  EXPECT_EQ(metadata, importer.GetDeclMetadata(imported)->GetUserID());
}

TEST_F(TestTsukiASTImporter, MetadataPropagationAfterCopying) {
  // Tests that AST metadata is propagated when copying declarations even
  // when the metadata was set after the declaration has already been copied.

  tsuki_utils::SourceASTWithRecord source;
  const lldb::user_id_t metadata = 123456;

  auto holder =
      std::make_unique<tsuki_utils::TypeSystemTsukiHolder>("target ast");
  auto *target_ast = holder->GetAST();

  TsukiASTImporter importer;
  tsuki::Decl *imported =
      importer.CopyDecl(&target_ast->getASTContext(), source.record_decl);
  ASSERT_NE(nullptr, imported);

  // The TagDecl has been imported. Now set the metadata of the source and
  // make sure the imported one will directly see it.
  source.ast->SetMetadataAsUserID(source.record_decl, metadata);

  // Check that we got the same Metadata.
  ASSERT_NE(std::nullopt, importer.GetDeclMetadata(imported));
  EXPECT_EQ(metadata, importer.GetDeclMetadata(imported)->GetUserID());
}

TEST_F(TestTsukiASTImporter, RecordLayout) {
  // Test that it is possible to register RecordDecl layouts and then later
  // correctly retrieve them.

  tsuki_utils::SourceASTWithRecord source;

  TsukiASTImporter importer;
  TsukiASTImporter::LayoutInfo layout_info;
  layout_info.bit_size = 15;
  layout_info.alignment = 2;
  layout_info.field_offsets[source.field_decl] = 1;
  importer.SetRecordLayout(source.record_decl, layout_info);

  uint64_t bit_size;
  uint64_t alignment;
  llvm::DenseMap<const tsuki::FieldDecl *, uint64_t> field_offsets;
  llvm::DenseMap<const tsuki::CXXRecordDecl *, tsuki::CharUnits> base_offsets;
  llvm::DenseMap<const tsuki::CXXRecordDecl *, tsuki::CharUnits> vbase_offsets;
  importer.LayoutRecordType(source.record_decl, bit_size, alignment,
                            field_offsets, base_offsets, vbase_offsets);

  EXPECT_EQ(15U, bit_size);
  EXPECT_EQ(2U, alignment);
  EXPECT_EQ(1U, field_offsets.size());
  EXPECT_EQ(1U, field_offsets[source.field_decl]);
  EXPECT_EQ(0U, base_offsets.size());
  EXPECT_EQ(0U, vbase_offsets.size());
}

TEST_F(TestTsukiASTImporter, RecordLayoutFromOrigin) {
  // Tests that we can retrieve the layout of a record that has
  // an origin with an already existing LayoutInfo. We expect
  // the layout to be retrieved from the TsukiASTImporter of the
  // origin decl.

  tsuki_utils::SourceASTWithRecord source;

  auto *dwarf_parser =
      llvm::cast<DWARFASTParserTsuki>(source.ast->GetDWARFParser());
  auto &importer = dwarf_parser->GetTsukiASTImporter();

  // Set the layout for the origin decl in the origin TsukiASTImporter.
  TsukiASTImporter::LayoutInfo layout_info;
  layout_info.bit_size = 32;
  layout_info.alignment = 16;
  layout_info.field_offsets[source.field_decl] = 1;
  importer.SetRecordLayout(source.record_decl, layout_info);

  auto holder =
      std::make_unique<tsuki_utils::TypeSystemTsukiHolder>("target ast");
  auto *target_ast = holder->GetAST();

  // Import the decl into a new TypeSystemTsuki.
  CompilerType imported = importer.CopyType(*target_ast, source.record_type);
  ASSERT_TRUE(imported.IsValid());

  auto *imported_decl = cast<CXXRecordDecl>(TsukiUtil::GetAsTagDecl(imported));
  TsukiASTImporter::DeclOrigin origin = importer.GetDeclOrigin(imported_decl);
  ASSERT_TRUE(origin.Valid());
  ASSERT_EQ(origin.decl, source.record_decl);

  uint64_t bit_size;
  uint64_t alignment;
  llvm::DenseMap<const tsuki::FieldDecl *, uint64_t> field_offsets;
  llvm::DenseMap<const tsuki::CXXRecordDecl *, tsuki::CharUnits> base_offsets;
  llvm::DenseMap<const tsuki::CXXRecordDecl *, tsuki::CharUnits> vbase_offsets;

  // Make sure we correctly read out the layout (despite not Having
  // called SetRecordLayout on the new TypeSystem's TsukiASTImporter).
  auto success =
      importer.LayoutRecordType(imported_decl, bit_size, alignment,
                                field_offsets, base_offsets, vbase_offsets);
  EXPECT_TRUE(success);

  EXPECT_EQ(32U, bit_size);
  EXPECT_EQ(16U, alignment);
  EXPECT_EQ(1U, field_offsets.size());
  EXPECT_EQ(1U, field_offsets[*imported_decl->field_begin()]);
  EXPECT_EQ(0U, base_offsets.size());
  EXPECT_EQ(0U, vbase_offsets.size());
}
