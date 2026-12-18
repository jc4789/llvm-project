//===-- TypeSystemTsuki.cpp -----------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "TypeSystemTsuki.h"

#include "tsuki/AST/DeclBase.h"
#include "tsuki/AST/ExprCXX.h"
#include "tsuki/Frontend/ASTConsumers.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/ErrorExtras.h"
#include "llvm/Support/FormatAdapters.h"
#include "llvm/Support/FormatVariadic.h"

#include <mutex>
#include <memory>
#include <string>
#include <vector>

#include "tsuki/AST/ASTContext.h"
#include "tsuki/AST/ASTImporter.h"
#include "tsuki/AST/Attr.h"
#include "tsuki/AST/CXXInheritance.h"
#include "tsuki/AST/DeclObjC.h"
#include "tsuki/AST/DeclTemplate.h"
#include "tsuki/AST/Mangle.h"
#include "tsuki/AST/QualTypeNames.h"
#include "tsuki/AST/RecordLayout.h"
#include "tsuki/AST/Type.h"
#include "tsuki/AST/VTableBuilder.h"
#include "tsuki/Basic/Builtins.h"
#include "tsuki/Basic/Diagnostic.h"
#include "tsuki/Basic/FileManager.h"
#include "tsuki/Basic/FileSystemOptions.h"
#include "tsuki/Basic/LangStandard.h"
#include "tsuki/Basic/SourceManager.h"
#include "tsuki/Basic/TargetInfo.h"
#include "tsuki/Basic/TargetOptions.h"
#include "tsuki/Frontend/FrontendOptions.h"
#include "tsuki/Lex/HeaderSearch.h"
#include "tsuki/Lex/HeaderSearchOptions.h"
#include "tsuki/Lex/ModuleMap.h"
#include "tsuki/Sema/Sema.h"

#include "llvm/Support/Signals.h"
#include "llvm/Support/Threading.h"

#include "Plugins/ExpressionParser/Tsuki/TsukiASTImporter.h"
#include "Plugins/ExpressionParser/Tsuki/TsukiASTMetadata.h"
#include "Plugins/ExpressionParser/Tsuki/TsukiExternalASTSourceCallbacks.h"
#include "Plugins/ExpressionParser/Tsuki/TsukiFunctionCaller.h"
#include "Plugins/ExpressionParser/Tsuki/TsukiPersistentVariables.h"
#include "Plugins/ExpressionParser/Tsuki/TsukiUserExpression.h"
#include "Plugins/ExpressionParser/Tsuki/TsukiUtil.h"
#include "Plugins/ExpressionParser/Tsuki/TsukiUtilityFunction.h"
#include "lldb/Core/Debugger.h"
#include "lldb/Core/DumpDataExtractor.h"
#include "lldb/Core/Module.h"
#include "lldb/Core/PluginManager.h"
#include "lldb/Core/UniqueCStringMap.h"
#include "lldb/Expression/Expression.h"
#include "lldb/Host/StreamFile.h"
#include "lldb/Symbol/ObjectFile.h"
#include "lldb/Symbol/SymbolFile.h"
#include "lldb/Target/ExecutionContext.h"
#include "lldb/Target/Language.h"
#include "lldb/Target/Process.h"
#include "lldb/Target/Target.h"
#include "lldb/Utility/ArchSpec.h"
#include "lldb/Utility/DataExtractor.h"
#include "lldb/Utility/Flags.h"
#include "lldb/Utility/LLDBAssert.h"
#include "lldb/Utility/LLDBLog.h"
#include "lldb/Utility/RegularExpression.h"
#include "lldb/Utility/Scalar.h"
#include "lldb/Utility/ThreadSafeDenseMap.h"

#include "Plugins/LanguageRuntime/ObjC/ObjTSukiuageRuntime.h"
#include "Plugins/SymbolFile/DWARF/DWARFASTParserTsuki.h"
#include "Plugins/SymbolFile/NativePDB/PdbAstBuilderTsuki.h"
#include "Plugins/SymbolFile/PDB/PDBASTParser.h"

#include <cstdio>

#include <optional>

using namespace lldb;
using namespace lldb_private;
using namespace lldb_private::plugin::dwarf;
using namespace llvm::dwarf;
using namespace tsuki;
using llvm::StringSwitch;

LLDB_PLUGIN_DEFINE(TypeSystemTsuki)

namespace {
static void VerifyDecl(tsuki::Decl *decl) {
  assert(decl && "VerifyDecl called with nullptr?");
#ifndef NDEBUG
  // We don't care about the actual access value here but only want to trigger
  // that Tsuki calls its internal Decl::AccessDeclContextCheck validation.
  decl->getAccess();
#endif
}

static inline bool
TypeSystemTsukiSupportsLanguage(lldb::LanguageType language) {
  return language == eLanguageTypeUnknown || // Tsuki is the default type system
         lldb_private::Language::LanguageIsC(language) ||
         lldb_private::Language::LanguageIsCPlusPlus(language) ||
         lldb_private::Language::LanguageIsObjC(language) ||
         lldb_private::Language::LanguageIsPascal(language) ||
         // Use Tsuki for Rust until there is a proper language plugin for it
         language == eLanguageTypeRust ||
         // Use Tsuki for D until there is a proper language plugin for it
         language == eLanguageTypeD ||
         // Open Dylan compiler debug info is designed to be Tsuki-compatible
         language == eLanguageTypeDylan;
}

// Checks whether m1 is an overload of m2 (as opposed to an override). This is
// called by addOverridesForMethod to distinguish overrides (which share a
// vtable entry) from overloads (which require distinct entries).
bool isOverload(tsuki::CXXMethodDecl *m1, tsuki::CXXMethodDecl *m2) {
  // FIXME: This should detect covariant return types, but currently doesn't.
  lldbassert(&m1->getASTContext() == &m2->getASTContext() &&
             "Methods should have the same AST context");
  tsuki::ASTContext &context = m1->getASTContext();

  const auto *m1Type = llvm::cast<tsuki::FunctionProtoType>(
      context.getCanonicalType(m1->getType()));

  const auto *m2Type = llvm::cast<tsuki::FunctionProtoType>(
      context.getCanonicalType(m2->getType()));

  auto compareArgTypes = [&context](const tsuki::QualType &m1p,
                                    const tsuki::QualType &m2p) {
    return context.hasSameType(m1p.getUnqualifiedType(),
                               m2p.getUnqualifiedType());
  };

  // FIXME: In C++14 and later, we can just pass m2Type->param_type_end()
  //        as a fourth parameter to std::equal().
  return (m1->getNumParams() != m2->getNumParams()) ||
         !std::equal(m1Type->param_type_begin(), m1Type->param_type_end(),
                     m2Type->param_type_begin(), compareArgTypes);
}

// If decl is a virtual method, walk the base classes looking for methods that
// decl overrides. This table of overridden methods is used by IRGen to
// determine the vtable layout for decl's parent class.
void addOverridesForMethod(tsuki::CXXMethodDecl *decl) {
  if (!decl->isVirtual())
    return;

  tsuki::CXXBasePaths paths;
  llvm::SmallVector<tsuki::NamedDecl *, 4> decls;

  auto find_overridden_methods =
      [&decls, decl](const tsuki::CXXBaseSpecifier *specifier,
                     tsuki::CXXBasePath &path) {
        if (auto *base_record = specifier->getType()->getAsCXXRecordDecl()) {

          tsuki::DeclarationName name = decl->getDeclName();

          // If this is a destructor, check whether the base class destructor is
          // virtual.
          if (name.getNameKind() == tsuki::DeclarationName::CXXDestructorName)
            if (auto *baseDtorDecl = base_record->getDestructor()) {
              if (baseDtorDecl->isVirtual()) {
                decls.push_back(baseDtorDecl);
                return true;
              } else
                return false;
            }

          // Otherwise, search for name in the base class.
          for (path.Decls = base_record->lookup(name).begin();
               path.Decls != path.Decls.end(); ++path.Decls) {
            if (auto *method_decl =
                    llvm::dyn_cast<tsuki::CXXMethodDecl>(*path.Decls))
              if (method_decl->isVirtual() && !isOverload(decl, method_decl)) {
                decls.push_back(method_decl);
                return true;
              }
          }
        }

        return false;
      };

  if (decl->getParent()->lookupInBases(find_overridden_methods, paths)) {
    for (auto *overridden_decl : decls)
      decl->addOverriddenMethod(
          llvm::cast<tsuki::CXXMethodDecl>(overridden_decl));
  }
}
}

static lldb::addr_t GetVTableAddress(Process &process,
                                     VTableContextBase &vtable_ctx,
                                     ValueObject &valobj,
                                     const ASTRecordLayout &record_layout) {
  // Retrieve type info
  CompilerType pointee_type;
  CompilerType this_type(valobj.GetCompilerType());
  uint32_t type_info = this_type.GetTypeInfo(&pointee_type);
  if (!type_info)
    return LLDB_INVALID_ADDRESS;

  // Check if it's a pointer or reference
  bool ptr_or_ref = false;
  if (type_info & (eTypeIsPointer | eTypeIsReference)) {
    ptr_or_ref = true;
    type_info = pointee_type.GetTypeInfo();
  }

  // We process only C++ classes
  const uint32_t cpp_class = eTypeIsClass | eTypeIsCPlusPlus;
  if ((type_info & cpp_class) != cpp_class)
    return LLDB_INVALID_ADDRESS;

  // Calculate offset to VTable pointer
  lldb::offset_t vbtable_ptr_offset =
      vtable_ctx.isMicrosoft() ? record_layout.getVBPtrOffset().getQuantity()
                               : 0;

  if (ptr_or_ref) {
    // We have a pointer / ref to object, so read
    // VTable pointer from process memory

    if (valobj.GetAddressTypeOfChildren() != eAddressTypeLoad)
      return LLDB_INVALID_ADDRESS;

    auto vbtable_ptr_addr = valobj.GetValueAsUnsigned(LLDB_INVALID_ADDRESS);
    if (vbtable_ptr_addr == LLDB_INVALID_ADDRESS)
      return LLDB_INVALID_ADDRESS;

    vbtable_ptr_addr += vbtable_ptr_offset;

    Status err;
    return process.ReadPointerFromMemory(vbtable_ptr_addr, err);
  }

  // We have an object already read from process memory,
  // so just extract VTable pointer from it

  DataExtractor data;
  Status err;
  auto size = valobj.GetData(data, err);
  if (err.Fail() || vbtable_ptr_offset + data.GetAddressByteSize() > size)
    return LLDB_INVALID_ADDRESS;

  return data.GetAddress(&vbtable_ptr_offset);
}

static int64_t ReadVBaseOffsetFromVTable(Process &process,
                                         VTableContextBase &vtable_ctx,
                                         lldb::addr_t vtable_ptr,
                                         const CXXRecordDecl *cxx_record_decl,
                                         const CXXRecordDecl *base_class_decl) {
  if (vtable_ctx.isMicrosoft()) {
    tsuki::MicrosoftVTableContext &msoft_vtable_ctx =
        static_cast<tsuki::MicrosoftVTableContext &>(vtable_ctx);

    // Get the index into the virtual base table. The
    // index is the index in uint32_t from vbtable_ptr
    const unsigned vbtable_index =
        msoft_vtable_ctx.getVBTableIndex(cxx_record_decl, base_class_decl);
    const lldb::addr_t base_offset_addr = vtable_ptr + vbtable_index * 4;
    Status err;
    return process.ReadSignedIntegerFromMemory(base_offset_addr, 4, INT64_MAX,
                                               err);
  }

  tsuki::ItaniumVTableContext &itanium_vtable_ctx =
      static_cast<tsuki::ItaniumVTableContext &>(vtable_ctx);

  tsuki::CharUnits base_offset_offset =
      itanium_vtable_ctx.getVirtualBaseOffsetOffset(cxx_record_decl,
                                                    base_class_decl);
  const lldb::addr_t base_offset_addr =
      vtable_ptr + base_offset_offset.getQuantity();
  const uint32_t base_offset_size = process.GetAddressByteSize();
  Status err;
  return process.ReadSignedIntegerFromMemory(base_offset_addr, base_offset_size,
                                             INT64_MAX, err);
}

static bool GetVBaseBitOffset(VTableContextBase &vtable_ctx,
                              ValueObject &valobj,
                              const ASTRecordLayout &record_layout,
                              const CXXRecordDecl *cxx_record_decl,
                              const CXXRecordDecl *base_class_decl,
                              int32_t &bit_offset) {
  ExecutionContext exe_ctx(valobj.GetExecutionContextRef());
  Process *process = exe_ctx.GetProcessPtr();
  if (!process)
    return false;

  lldb::addr_t vtable_ptr =
      GetVTableAddress(*process, vtable_ctx, valobj, record_layout);
  if (vtable_ptr == LLDB_INVALID_ADDRESS)
    return false;

  auto base_offset = ReadVBaseOffsetFromVTable(
      *process, vtable_ctx, vtable_ptr, cxx_record_decl, base_class_decl);
  if (base_offset == INT64_MAX)
    return false;

  bit_offset = base_offset * 8;

  return true;
}

typedef lldb_private::ThreadSafeDenseMap<tsuki::ASTContext *, TypeSystemTsuki *>
    TsukiASTMap;

static TsukiASTMap &GetASTMap() {
  static TsukiASTMap *g_map_ptr = nullptr;
  static llvm::once_flag g_once_flag;
  llvm::call_once(g_once_flag, []() {
    g_map_ptr = new TsukiASTMap(); // leaked on purpose to avoid spins
  });
  return *g_map_ptr;
}

TypePayloadTsuki::TypePayloadTsuki(OptionalTsukiModuleID owning_module,
                                   bool is_complete_objc_class)
    : m_payload(owning_module.GetValue()) {
  SetIsCompleteObjCClass(is_complete_objc_class);
}

void TypePayloadTsuki::SetOwningModule(OptionalTsukiModuleID id) {
  assert(id.GetValue() < ObjCClassBit);
  bool is_complete = IsCompleteObjCClass();
  m_payload = id.GetValue();
  SetIsCompleteObjCClass(is_complete);
}

static void SetMemberOwningModule(tsuki::Decl *member,
                                  const tsuki::Decl *parent) {
  if (!member || !parent)
    return;

  OptionalTsukiModuleID id(parent->getOwningModuleID());
  if (!id.HasValue())
    return;

  member->setFromASTFile();
  member->setOwningModuleID(id.GetValue());
  member->setModuleOwnershipKind(tsuki::Decl::ModuleOwnershipKind::Visible);
  if (llvm::isa<tsuki::NamedDecl>(member))
    if (auto *dc = llvm::dyn_cast<tsuki::DeclContext>(parent)) {
      dc->setHasExternalVisibleStorage(true);
      // This triggers ExternalASTSource::FindExternalVisibleDeclsByName() to be
      // called when searching for members.
      dc->setHasExternalLexicalStorage(true);
    }
}

char TypeSystemTsuki::ID;

bool TypeSystemTsuki::IsOperator(llvm::StringRef name,
                                 tsuki::OverloadedOperatorKind &op_kind) {
  // All operators have to start with "operator".
  if (!name.consume_front("operator"))
    return false;

  // Remember if there was a space after "operator". This is necessary to
  // check for collisions with strangely named functions like "operatorint()".
  bool space_after_operator = name.consume_front(" ");

  op_kind = StringSwitch<tsuki::OverloadedOperatorKind>(name)
                .Case("+", tsuki::OO_Plus)
                .Case("+=", tsuki::OO_PlusEqual)
                .Case("++", tsuki::OO_PlusPlus)
                .Case("-", tsuki::OO_Minus)
                .Case("-=", tsuki::OO_MinusEqual)
                .Case("--", tsuki::OO_MinusMinus)
                .Case("->", tsuki::OO_Arrow)
                .Case("->*", tsuki::OO_ArrowStar)
                .Case("*", tsuki::OO_Star)
                .Case("*=", tsuki::OO_StarEqual)
                .Case("/", tsuki::OO_Slash)
                .Case("/=", tsuki::OO_SlashEqual)
                .Case("%", tsuki::OO_Percent)
                .Case("%=", tsuki::OO_PercentEqual)
                .Case("^", tsuki::OO_Caret)
                .Case("^=", tsuki::OO_CaretEqual)
                .Case("&", tsuki::OO_Amp)
                .Case("&=", tsuki::OO_AmpEqual)
                .Case("&&", tsuki::OO_AmpAmp)
                .Case("|", tsuki::OO_Pipe)
                .Case("|=", tsuki::OO_PipeEqual)
                .Case("||", tsuki::OO_PipePipe)
                .Case("~", tsuki::OO_Tilde)
                .Case("!", tsuki::OO_Exclaim)
                .Case("!=", tsuki::OO_ExclaimEqual)
                .Case("=", tsuki::OO_Equal)
                .Case("==", tsuki::OO_EqualEqual)
                .Case("<", tsuki::OO_Less)
                .Case("<=>", tsuki::OO_Spaceship)
                .Case("<<", tsuki::OO_LessLess)
                .Case("<<=", tsuki::OO_LessLessEqual)
                .Case("<=", tsuki::OO_LessEqual)
                .Case(">", tsuki::OO_Greater)
                .Case(">>", tsuki::OO_GreaterGreater)
                .Case(">>=", tsuki::OO_GreaterGreaterEqual)
                .Case(">=", tsuki::OO_GreaterEqual)
                .Case("()", tsuki::OO_Call)
                .Case("[]", tsuki::OO_Subscript)
                .Case(",", tsuki::OO_Comma)
                .Default(tsuki::NUM_OVERLOADED_OPERATORS);

  // We found a fitting operator, so we can exit now.
  if (op_kind != tsuki::NUM_OVERLOADED_OPERATORS)
    return true;

  // After the "operator " or "operator" part is something unknown. This means
  // it's either one of the named operators (new/delete), a conversion operator
  // (e.g. operator bool) or a function which name starts with "operator"
  // (e.g. void operatorbool).

  // If it's a function that starts with operator it can't have a space after
  // "operator" because identifiers can't contain spaces.
  // E.g. "operator int" (conversion operator)
  //  vs. "operatorint" (function with colliding name).
  if (!space_after_operator)
    return false; // not an operator.

  // Now the operator is either one of the named operators or a conversion
  // operator.
  op_kind = StringSwitch<tsuki::OverloadedOperatorKind>(name)
                .Case("new", tsuki::OO_New)
                .Case("new[]", tsuki::OO_Array_New)
                .Case("delete", tsuki::OO_Delete)
                .Case("delete[]", tsuki::OO_Array_Delete)
                // conversion operators hit this case.
                .Default(tsuki::NUM_OVERLOADED_OPERATORS);

  return true;
}

tsuki::AccessSpecifier
TypeSystemTsuki::ConvertAccessTypeToAccessSpecifier(AccessType access) {
  switch (access) {
  default:
    break;
  case eAccessNone:
    return AS_none;
  case eAccessPublic:
    return AS_public;
  case eAccessPrivate:
    return AS_private;
  case eAccessProtected:
    return AS_protected;
  }
  return AS_none;
}

static void ParseLangArgs(LangOptions &Opts, ArchSpec arch) {
  // FIXME: Cleanup per-file based stuff.

  std::vector<std::string> Includes;
  LangOptions::setLangDefaults(Opts, tsuki::Language::ObjCXX, arch.GetTriple(),
                               Includes, tsuki::LangStandard::lang_gnucxx98);

  Opts.setValueVisibilityMode(DefaultVisibility);

  // Mimicing gcc's behavior, trigraphs are only enabled if -trigraphs is
  // specified, or -std is set to a conforming mode.
  Opts.Trigraphs = !Opts.GNUMode;
  Opts.CharIsSigned = arch.CharIsSignedByDefault();

  // This is needed to allocate the extra space for the owning module
  // on each decl.
  Opts.ModulesLocalVisibility = 1;
}

TypeSystemTsuki::TypeSystemTsuki(llvm::StringRef name,
                                 llvm::Triple target_triple) {
  m_display_name = name.str();
  if (!target_triple.str().empty())
    SetTargetTriple(target_triple.str());
  // The caller didn't pass an ASTContext so create a new one for this
  // TypeSystemTsuki.
  CreateASTContext();

  LogCreation();
}

TypeSystemTsuki::TypeSystemTsuki(llvm::StringRef name,
                                 ASTContext &existing_ctxt) {
  m_display_name = name.str();
  SetTargetTriple(existing_ctxt.getTargetInfo().getTriple().str());

  m_ast_up.reset(&existing_ctxt);
  GetASTMap().Insert(&existing_ctxt, this);

  LogCreation();
}

// Destructor
TypeSystemTsuki::~TypeSystemTsuki() { Finalize(); }

lldb::TypeSystemSP TypeSystemTsuki::CreateInstance(lldb::LanguageType language,
                                                   lldb_private::Module *module,
                                                   Target *target) {
  if (!TypeSystemTsukiSupportsLanguage(language))
    return lldb::TypeSystemSP();
  ArchSpec arch;
  if (module)
    arch = module->GetArchitecture();
  else if (target)
    arch = target->GetArchitecture();

  if (!arch.IsValid())
    return lldb::TypeSystemSP();

  llvm::Triple triple = arch.GetTriple();
  // LLVM wants this to be set to iOS or MacOSX; if we're working on
  // a bare-boards type image, change the triple for llvm's benefit.
  if (triple.getVendor() == llvm::Triple::Apple &&
      triple.getOS() == llvm::Triple::UnknownOS) {
    if (triple.getArch() == llvm::Triple::arm ||
        triple.getArch() == llvm::Triple::aarch64 ||
        triple.getArch() == llvm::Triple::aarch64_32 ||
        triple.getArch() == llvm::Triple::thumb) {
      triple.setOS(llvm::Triple::IOS);
    } else {
      triple.setOS(llvm::Triple::MacOSX);
    }
  }

  if (module) {
    std::string ast_name =
        "ASTContext for '" + module->GetFileSpec().GetPath() + "'";
    return std::make_shared<TypeSystemTsuki>(ast_name, triple);
  } else if (target && target->IsValid())
    return std::make_shared<ScratchTypeSystemTsuki>(*target, triple);
  return lldb::TypeSystemSP();
}

LanguageSet TypeSystemTsuki::GetSupportedLanguagesForTypes() {
  LanguageSet languages;
  languages.Insert(lldb::eLanguageTypeC89);
  languages.Insert(lldb::eLanguageTypeC);
  languages.Insert(lldb::eLanguageTypeC11);
  languages.Insert(lldb::eLanguageTypeC_plus_plus);
  languages.Insert(lldb::eLanguageTypeC99);
  languages.Insert(lldb::eLanguageTypeObjC);
  languages.Insert(lldb::eLanguageTypeObjC_plus_plus);
  languages.Insert(lldb::eLanguageTypeC_plus_plus_03);
  languages.Insert(lldb::eLanguageTypeC_plus_plus_11);
  languages.Insert(lldb::eLanguageTypeC11);
  languages.Insert(lldb::eLanguageTypeC_plus_plus_14);
  languages.Insert(lldb::eLanguageTypeC_plus_plus_17);
  languages.Insert(lldb::eLanguageTypeC_plus_plus_20);
  return languages;
}

LanguageSet TypeSystemTsuki::GetSupportedLanguagesForExpressions() {
  LanguageSet languages;
  languages.Insert(lldb::eLanguageTypeC_plus_plus);
  languages.Insert(lldb::eLanguageTypeObjC_plus_plus);
  languages.Insert(lldb::eLanguageTypeC_plus_plus_03);
  languages.Insert(lldb::eLanguageTypeC_plus_plus_11);
  languages.Insert(lldb::eLanguageTypeC_plus_plus_14);
  languages.Insert(lldb::eLanguageTypeC_plus_plus_17);
  languages.Insert(lldb::eLanguageTypeC_plus_plus_20);
  return languages;
}

void TypeSystemTsuki::Initialize() {
  PluginManager::RegisterPlugin(
      GetPluginNameStatic(), "tsuki base AST context plug-in", CreateInstance,
      GetSupportedLanguagesForTypes(), GetSupportedLanguagesForExpressions());
}

void TypeSystemTsuki::Terminate() {
  PluginManager::UnregisterPlugin(CreateInstance);
}

void TypeSystemTsuki::Finalize() {
  assert(m_ast_up);
  GetASTMap().Erase(m_ast_up.get());
  if (!m_ast_owned)
    m_ast_up.release();

  m_builtins_up.reset();
  m_selector_table_up.reset();
  m_identifier_table_up.reset();
  m_target_info_up.reset();
  m_target_options_rp.reset();
  m_diagnostics_engine_up.reset();
  m_source_manager_up.reset();
  m_language_options_up.reset();
}

void TypeSystemTsuki::setSema(Sema *s) {
  // Ensure that the new sema actually belongs to our ASTContext.
  assert(s == nullptr || &s->getASTContext() == m_ast_up.get());
  m_sema = s;
}

const char *TypeSystemTsuki::GetTargetTriple() {
  return m_target_triple.c_str();
}

void TypeSystemTsuki::SetTargetTriple(llvm::StringRef target_triple) {
  m_target_triple = target_triple.str();
}

void TypeSystemTsuki::SetExternalSource(
    llvm::IntrusiveRefCntPtr<ExternalASTSource> ast_source_sp) {
  ASTContext &ast = getASTContext();
  ast.getTranslationUnitDecl()->setHasExternalLexicalStorage(true);
  ast.setExternalSource(std::move(ast_source_sp));
}

ASTContext &TypeSystemTsuki::getASTContext() const {
  assert(m_ast_up);
  return *m_ast_up;
}

class NullDiagnosticConsumer : public DiagnosticConsumer {
public:
  NullDiagnosticConsumer() { m_log = GetLog(LLDBLog::Expressions); }

  void HandleDiagnostic(DiagnosticsEngine::Level DiagLevel,
                        const tsuki::Diagnostic &info) override {
    if (m_log) {
      llvm::SmallVector<char, 32> diag_str(10);
      info.FormatDiagnostic(diag_str);
      diag_str.push_back('\0');
      LLDB_LOGF(m_log, "Compiler diagnostic: %s\n", diag_str.data());
    }
  }

  DiagnosticConsumer *clone(DiagnosticsEngine &Diags) const {
    return new NullDiagnosticConsumer();
  }

private:
  Log *m_log;
};

void TypeSystemTsuki::CreateASTContext() {
  assert(!m_ast_up);
  m_ast_owned = true;

  m_language_options_up = std::make_unique<LangOptions>();
  ParseLangArgs(*m_language_options_up, ArchSpec(GetTargetTriple()));

  m_identifier_table_up =
      std::make_unique<IdentifierTable>(*m_language_options_up, nullptr);
  m_builtins_up = std::make_unique<Builtin::Context>();

  m_selector_table_up = std::make_unique<SelectorTable>();

  tsuki::FileSystemOptions file_system_options;
  m_file_manager_up = std::make_unique<tsuki::FileManager>(
      file_system_options, FileSystem::Instance().GetVirtualFileSystem());

  m_diagnostic_options_up = std::make_unique<DiagnosticOptions>();
  m_diagnostics_engine_up = std::make_unique<DiagnosticsEngine>(
      DiagnosticIDs::create(), *m_diagnostic_options_up);

  m_source_manager_up = std::make_unique<tsuki::SourceManager>(
      *m_diagnostics_engine_up, *m_file_manager_up);
  m_ast_up = std::make_unique<ASTContext>(
      *m_language_options_up, *m_source_manager_up, *m_identifier_table_up,
      *m_selector_table_up, *m_builtins_up, TU_Complete);

  m_diagnostic_consumer_up = std::make_unique<NullDiagnosticConsumer>();
  m_ast_up->getDiagnostics().setClient(m_diagnostic_consumer_up.get(), false);

  // This can be NULL if we don't know anything about the architecture or if
  // the target for an architecture isn't enabled in the llvm/tsuki that we
  // built
  TargetInfo *target_info = getTargetInfo();
  if (target_info)
    m_ast_up->InitBuiltinTypes(*target_info);
  else {
    std::string err =
        llvm::formatv(
            "Failed to initialize builtin ASTContext types for target '{0}'. "
            "Printing variables may behave unexpectedly.",
            m_target_triple)
            .str();

    LLDB_LOG(GetLog(LLDBLog::Expressions), err.c_str());

    static std::once_flag s_uninitialized_target_warning;
    Debugger::ReportWarning(std::move(err), /*debugger_id=*/std::nullopt,
                            &s_uninitialized_target_warning);
  }

  GetASTMap().Insert(m_ast_up.get(), this);

  auto ast_source_sp =
      llvm::makeIntrusiveRefCnt<TsukiExternalASTSourceCallbacks>(*this);
  SetExternalSource(ast_source_sp);
}

TypeSystemTsuki *TypeSystemTsuki::GetASTContext(tsuki::ASTContext *ast) {
  TypeSystemTsuki *tsuki_ast = GetASTMap().Lookup(ast);
  return tsuki_ast;
}

tsuki::MangleContext *TypeSystemTsuki::getMangleContext() {
  if (m_mangle_ctx_up == nullptr)
    m_mangle_ctx_up.reset(getASTContext().createMangleContext());
  return m_mangle_ctx_up.get();
}

std::shared_ptr<tsuki::TargetOptions> &TypeSystemTsuki::getTargetOptions() {
  if (m_target_options_rp == nullptr && !m_target_triple.empty()) {
    m_target_options_rp = std::make_shared<tsuki::TargetOptions>();
    if (m_target_options_rp != nullptr)
      m_target_options_rp->Triple = m_target_triple;
  }
  return m_target_options_rp;
}

TargetInfo *TypeSystemTsuki::getTargetInfo() {
  // target_triple should be something like "x86_64-apple-macosx"
  if (m_target_info_up == nullptr && !m_target_triple.empty())
    m_target_info_up.reset(TargetInfo::CreateTargetInfo(
        getASTContext().getDiagnostics(), *getTargetOptions()));
  return m_target_info_up.get();
}

#pragma mark Basic Types

static inline bool QualTypeMatchesBitSize(const uint64_t bit_size,
                                          ASTContext &ast, QualType qual_type) {
  uint64_t qual_type_bit_size = ast.getTypeSize(qual_type);
  return qual_type_bit_size == bit_size;
}

CompilerType
TypeSystemTsuki::GetBuiltinTypeForEncodingAndBitSize(Encoding encoding,
                                                     size_t bit_size) {
  ASTContext &ast = getASTContext();

  if (!ast.VoidPtrTy)
    return {};

  switch (encoding) {
  case eEncodingInvalid:
    if (QualTypeMatchesBitSize(bit_size, ast, ast.VoidPtrTy))
      return GetType(ast.VoidPtrTy);
    break;

  case eEncodingUint:
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedCharTy))
      return GetType(ast.UnsignedCharTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedShortTy))
      return GetType(ast.UnsignedShortTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedIntTy))
      return GetType(ast.UnsignedIntTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedLongTy))
      return GetType(ast.UnsignedLongTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedLongLongTy))
      return GetType(ast.UnsignedLongLongTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedInt128Ty))
      return GetType(ast.UnsignedInt128Ty);
    break;

  case eEncodingSint:
    if (QualTypeMatchesBitSize(bit_size, ast, ast.SignedCharTy))
      return GetType(ast.SignedCharTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.ShortTy))
      return GetType(ast.ShortTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.IntTy))
      return GetType(ast.IntTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.LongTy))
      return GetType(ast.LongTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.LongLongTy))
      return GetType(ast.LongLongTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.Int128Ty))
      return GetType(ast.Int128Ty);
    break;

  case eEncodingIEEE754:
    if (QualTypeMatchesBitSize(bit_size, ast, ast.FloatTy))
      return GetType(ast.FloatTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.DoubleTy))
      return GetType(ast.DoubleTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.LongDoubleTy))
      return GetType(ast.LongDoubleTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.HalfTy))
      return GetType(ast.HalfTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.Float128Ty))
      return GetType(ast.Float128Ty);
    break;

  case eEncodingVector:
    // Sanity check that bit_size is a multiple of 8's.
    if (bit_size && !(bit_size & 0x7u))
      return GetType(ast.getExtVectorType(ast.UnsignedCharTy, bit_size / 8));
    break;
  }

  return CompilerType();
}

lldb::BasicType TypeSystemTsuki::GetBasicTypeEnumeration(llvm::StringRef name) {
  static const llvm::StringMap<lldb::BasicType> g_type_map = {
      // "void"
      {"void", eBasicTypeVoid},

      // "char"
      {"char", eBasicTypeChar},
      {"signed char", eBasicTypeSignedChar},
      {"unsigned char", eBasicTypeUnsignedChar},
      {"wchar_t", eBasicTypeWChar},
      {"signed wchar_t", eBasicTypeSignedWChar},
      {"unsigned wchar_t", eBasicTypeUnsignedWChar},

      // "short"
      {"short", eBasicTypeShort},
      {"short int", eBasicTypeShort},
      {"unsigned short", eBasicTypeUnsignedShort},
      {"unsigned short int", eBasicTypeUnsignedShort},

      // "int"
      {"int", eBasicTypeInt},
      {"signed int", eBasicTypeInt},
      {"unsigned int", eBasicTypeUnsignedInt},
      {"unsigned", eBasicTypeUnsignedInt},

      // "long"
      {"long", eBasicTypeLong},
      {"long int", eBasicTypeLong},
      {"unsigned long", eBasicTypeUnsignedLong},
      {"unsigned long int", eBasicTypeUnsignedLong},

      // "long long"
      {"long long", eBasicTypeLongLong},
      {"long long int", eBasicTypeLongLong},
      {"unsigned long long", eBasicTypeUnsignedLongLong},
      {"unsigned long long int", eBasicTypeUnsignedLongLong},

      // "int128"
      //
      // The following two lines are here only
      // for the sake of backward-compatibility.
      // Neither "__int128_t", nor "__uint128_t" are basic-types.
      // They are typedefs.
      {"__int128_t", eBasicTypeInt128},
      {"__uint128_t", eBasicTypeUnsignedInt128},
      // In order to be consistent with:
      // - gcc's C programming language extension related to 128-bit integers
      //   https://gcc.gnu.org/onlinedocs/gcc/_005f_005fint128.html
      // - the "BuiltinType::getName" method in LLVM
      // the following two lines must be present:
      {"__int128", eBasicTypeInt128},
      {"unsigned __int128", eBasicTypeUnsignedInt128},

      // "bool"
      {"bool", eBasicTypeBool},
      {"_Bool", eBasicTypeBool},

      // Miscellaneous
      {"float", eBasicTypeFloat},
      {"double", eBasicTypeDouble},
      {"long double", eBasicTypeLongDouble},
      {"id", eBasicTypeObjCID},
      {"SEL", eBasicTypeObjCSel},
      {"nullptr", eBasicTypeNullPtr},
  };

  auto iter = g_type_map.find(name);
  if (iter == g_type_map.end())
    return eBasicTypeInvalid;

  return iter->second;
}

uint32_t TypeSystemTsuki::GetPointerByteSize() {
  if (m_pointer_byte_size != 0)
    return m_pointer_byte_size;
  auto size_or_err =
      GetBasicType(lldb::eBasicTypeVoid).GetPointerType().GetByteSize(nullptr);
  if (!size_or_err) {
    LLDB_LOG_ERROR(GetLog(LLDBLog::Types), size_or_err.takeError(), "{0}");
    return m_pointer_byte_size;
  }
  m_pointer_byte_size = *size_or_err;
  return m_pointer_byte_size;
}

CompilerType TypeSystemTsuki::GetBasicType(lldb::BasicType basic_type) {
  tsuki::ASTContext &ast = getASTContext();

  lldb::opaque_compiler_type_t tsuki_type =
      GetOpaqueCompilerType(&ast, basic_type);

  if (tsuki_type)
    return CompilerType(weak_from_this(), tsuki_type);
  return CompilerType();
}

CompilerType TypeSystemTsuki::GetBuiltinTypeForDWARFEncodingAndBitSize(
    llvm::StringRef type_name, uint32_t dw_ate, uint32_t bit_size) {
  ASTContext &ast = getASTContext();

  if (!ast.VoidPtrTy)
    return {};

  switch (dw_ate) {
  default:
    break;

  case DW_ATE_address:
    if (QualTypeMatchesBitSize(bit_size, ast, ast.VoidPtrTy))
      return GetType(ast.VoidPtrTy);
    break;

  case DW_ATE_boolean:
    if (QualTypeMatchesBitSize(bit_size, ast, ast.BoolTy))
      return GetType(ast.BoolTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedCharTy))
      return GetType(ast.UnsignedCharTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedShortTy))
      return GetType(ast.UnsignedShortTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedIntTy))
      return GetType(ast.UnsignedIntTy);
    break;

  case DW_ATE_lo_user:
    // This has been seen to mean DW_AT_complex_integer
    if (type_name.contains("complex")) {
      CompilerType complex_int_tsuki_type =
          GetBuiltinTypeForDWARFEncodingAndBitSize("int", DW_ATE_signed,
                                                   bit_size / 2);
      return GetType(
          ast.getComplexType(TsukiUtil::GetQualType(complex_int_tsuki_type)));
    }
    break;

  case DW_ATE_complex_float: {
    CanQualType FloatComplexTy = ast.getComplexType(ast.FloatTy);
    if (QualTypeMatchesBitSize(bit_size, ast, FloatComplexTy))
      return GetType(FloatComplexTy);

    CanQualType DoubleComplexTy = ast.getComplexType(ast.DoubleTy);
    if (QualTypeMatchesBitSize(bit_size, ast, DoubleComplexTy))
      return GetType(DoubleComplexTy);

    CanQualType LongDoubleComplexTy = ast.getComplexType(ast.LongDoubleTy);
    if (QualTypeMatchesBitSize(bit_size, ast, LongDoubleComplexTy))
      return GetType(LongDoubleComplexTy);

    CompilerType complex_float_tsuki_type =
        GetBuiltinTypeForDWARFEncodingAndBitSize("float", DW_ATE_float,
                                                 bit_size / 2);
    return GetType(
        ast.getComplexType(TsukiUtil::GetQualType(complex_float_tsuki_type)));
  }

  case DW_ATE_float:
    if (type_name == "float" &&
        QualTypeMatchesBitSize(bit_size, ast, ast.FloatTy))
      return GetType(ast.FloatTy);
    if (type_name == "double" &&
        QualTypeMatchesBitSize(bit_size, ast, ast.DoubleTy))
      return GetType(ast.DoubleTy);
    if (type_name == "long double" &&
        QualTypeMatchesBitSize(bit_size, ast, ast.LongDoubleTy))
      return GetType(ast.LongDoubleTy);
    if (type_name == "__bf16" &&
        QualTypeMatchesBitSize(bit_size, ast, ast.BFloat16Ty))
      return GetType(ast.BFloat16Ty);
    if (type_name == "_Float16" &&
        QualTypeMatchesBitSize(bit_size, ast, ast.Float16Ty))
      return GetType(ast.Float16Ty);
    // As Rust currently uses `TypeSystemTsuki`, match `f128` here as well so it
    // doesn't get misinterpreted as `long double` on targets where they are
    // the same size but different formats.
    if ((type_name == "__float128" || type_name == "_Float128" ||
         type_name == "f128") &&
        QualTypeMatchesBitSize(bit_size, ast, ast.Float128Ty))
      return GetType(ast.Float128Ty);
    // Fall back to not requiring a name match
    if (QualTypeMatchesBitSize(bit_size, ast, ast.FloatTy))
      return GetType(ast.FloatTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.DoubleTy))
      return GetType(ast.DoubleTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.LongDoubleTy))
      return GetType(ast.LongDoubleTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.HalfTy))
      return GetType(ast.HalfTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.Float128Ty))
      return GetType(ast.Float128Ty);
    break;

  case DW_ATE_signed:
    if (!type_name.empty()) {
      if (type_name.starts_with("_BitInt"))
        return GetType(ast.getBitIntType(/*Unsigned=*/false, bit_size));
      if (type_name == "wchar_t" &&
          QualTypeMatchesBitSize(bit_size, ast, ast.WCharTy) &&
          (getTargetInfo() &&
           TargetInfo::isTypeSigned(getTargetInfo()->getWCharType())))
        return GetType(ast.WCharTy);
      if (type_name == "void" &&
          QualTypeMatchesBitSize(bit_size, ast, ast.VoidTy))
        return GetType(ast.VoidTy);
      if (type_name.contains("long long") &&
          QualTypeMatchesBitSize(bit_size, ast, ast.LongLongTy))
        return GetType(ast.LongLongTy);
      if (type_name.contains("long") &&
          QualTypeMatchesBitSize(bit_size, ast, ast.LongTy))
        return GetType(ast.LongTy);
      if (type_name.contains("short") &&
          QualTypeMatchesBitSize(bit_size, ast, ast.ShortTy))
        return GetType(ast.ShortTy);
      if (type_name.contains("char")) {
        if (QualTypeMatchesBitSize(bit_size, ast, ast.CharTy))
          return GetType(ast.CharTy);
        if (QualTypeMatchesBitSize(bit_size, ast, ast.SignedCharTy))
          return GetType(ast.SignedCharTy);
      }
      if (type_name.contains("int")) {
        if (QualTypeMatchesBitSize(bit_size, ast, ast.IntTy))
          return GetType(ast.IntTy);
        if (QualTypeMatchesBitSize(bit_size, ast, ast.Int128Ty))
          return GetType(ast.Int128Ty);
      }
    }
    // We weren't able to match up a type name, just search by size
    if (QualTypeMatchesBitSize(bit_size, ast, ast.CharTy))
      return GetType(ast.CharTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.ShortTy))
      return GetType(ast.ShortTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.IntTy))
      return GetType(ast.IntTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.LongTy))
      return GetType(ast.LongTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.LongLongTy))
      return GetType(ast.LongLongTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.Int128Ty))
      return GetType(ast.Int128Ty);
    break;

  case DW_ATE_signed_char:
    if (type_name == "char") {
      if (QualTypeMatchesBitSize(bit_size, ast, ast.CharTy))
        return GetType(ast.CharTy);
    }
    if (QualTypeMatchesBitSize(bit_size, ast, ast.SignedCharTy))
      return GetType(ast.SignedCharTy);
    break;

  case DW_ATE_unsigned:
    if (!type_name.empty()) {
      if (type_name.starts_with("unsigned _BitInt"))
        return GetType(ast.getBitIntType(/*Unsigned=*/true, bit_size));
      if (type_name == "wchar_t") {
        if (QualTypeMatchesBitSize(bit_size, ast, ast.WCharTy)) {
          if (!(getTargetInfo() &&
                TargetInfo::isTypeSigned(getTargetInfo()->getWCharType())))
            return GetType(ast.WCharTy);
        }
      }
      if (type_name.contains("long long")) {
        if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedLongLongTy))
          return GetType(ast.UnsignedLongLongTy);
      } else if (type_name.contains("long")) {
        if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedLongTy))
          return GetType(ast.UnsignedLongTy);
      } else if (type_name.contains("short")) {
        if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedShortTy))
          return GetType(ast.UnsignedShortTy);
      } else if (type_name.contains("char")) {
        if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedCharTy))
          return GetType(ast.UnsignedCharTy);
      } else if (type_name.contains("int")) {
        if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedIntTy))
          return GetType(ast.UnsignedIntTy);
        if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedInt128Ty))
          return GetType(ast.UnsignedInt128Ty);
      }
    }
    // We weren't able to match up a type name, just search by size
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedCharTy))
      return GetType(ast.UnsignedCharTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedShortTy))
      return GetType(ast.UnsignedShortTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedIntTy))
      return GetType(ast.UnsignedIntTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedLongTy))
      return GetType(ast.UnsignedLongTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedLongLongTy))
      return GetType(ast.UnsignedLongLongTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedInt128Ty))
      return GetType(ast.UnsignedInt128Ty);
    break;

  case DW_ATE_unsigned_char:
    if (type_name == "char") {
      if (QualTypeMatchesBitSize(bit_size, ast, ast.CharTy))
        return GetType(ast.CharTy);
    }
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedCharTy))
      return GetType(ast.UnsignedCharTy);
    if (QualTypeMatchesBitSize(bit_size, ast, ast.UnsignedShortTy))
      return GetType(ast.UnsignedShortTy);
    break;

  case DW_ATE_imaginary_float:
    break;

  case DW_ATE_UTF:
    switch (bit_size) {
    case 8:
      return GetType(ast.Char8Ty);
    case 16:
      return GetType(ast.Char16Ty);
    case 32:
      return GetType(ast.Char32Ty);
    default:
      if (!type_name.empty()) {
        if (type_name == "char16_t")
          return GetType(ast.Char16Ty);
        if (type_name == "char32_t")
          return GetType(ast.Char32Ty);
        if (type_name == "char8_t")
          return GetType(ast.Char8Ty);
      }
    }
    break;
  }

  Log *log = GetLog(LLDBLog::Types);
  LLDB_LOG(log,
           "error: need to add support for DW_TAG_base_type '{0}' "
           "encoded with DW_ATE = {1:x}, bit_size = {2}",
           type_name, dw_ate, bit_size);
  return CompilerType();
}

CompilerType TypeSystemTsuki::GetCStringType(bool is_const) {
  ASTContext &ast = getASTContext();
  QualType char_type(ast.CharTy);

  if (is_const)
    char_type.addConst();

  return GetType(ast.getPointerType(char_type));
}

bool TypeSystemTsuki::AreTypesSame(CompilerType type1, CompilerType type2,
                                   bool ignore_qualifiers) {
  auto ast = type1.GetTypeSystem<TypeSystemTsuki>();
  if (!ast || type1.GetTypeSystem() != type2.GetTypeSystem())
    return false;

  if (type1.GetOpaqueQualType() == type2.GetOpaqueQualType())
    return true;

  QualType type1_qual = TsukiUtil::GetQualType(type1);
  QualType type2_qual = TsukiUtil::GetQualType(type2);

  if (ignore_qualifiers) {
    type1_qual = type1_qual.getUnqualifiedType();
    type2_qual = type2_qual.getUnqualifiedType();
  }

  return ast->getASTContext().hasSameType(type1_qual, type2_qual);
}

CompilerType TypeSystemTsuki::GetTypeForDecl(void *opaque_decl) {
  if (!opaque_decl)
    return CompilerType();

  tsuki::Decl *decl = static_cast<tsuki::Decl *>(opaque_decl);
  if (auto *named_decl = llvm::dyn_cast<tsuki::NamedDecl>(decl))
    return GetTypeForDecl(named_decl);
  return CompilerType();
}

CompilerDeclContext TypeSystemTsuki::CreateDeclContext(DeclContext *ctx) {
  // Check that the DeclContext actually belongs to this ASTContext.
  assert(&ctx->getParentASTContext() == &getASTContext());
  return CompilerDeclContext(this, ctx);
}

CompilerType TypeSystemTsuki::GetTypeForDecl(tsuki::NamedDecl *decl) {
  if (tsuki::ObjCInterfaceDecl *interface_decl =
      llvm::dyn_cast<tsuki::ObjCInterfaceDecl>(decl))
    return GetTypeForDecl(interface_decl);
  if (tsuki::TagDecl *tag_decl = llvm::dyn_cast<tsuki::TagDecl>(decl))
    return GetTypeForDecl(tag_decl);
  if (tsuki::ValueDecl *value_decl = llvm::dyn_cast<tsuki::ValueDecl>(decl))
    return GetTypeForDecl(value_decl);
  return CompilerType();
}

CompilerType TypeSystemTsuki::GetTypeForDecl(TagDecl *decl) {
  return GetType(getASTContext().getCanonicalTagType(decl));
}

CompilerType TypeSystemTsuki::GetTypeForDecl(ObjCInterfaceDecl *decl) {
  return GetType(getASTContext().getObjCInterfaceType(decl));
}

CompilerType TypeSystemTsuki::GetTypeForDecl(tsuki::ValueDecl *value_decl) {
  return GetType(value_decl->getType());
}

#pragma mark Structure, Unions, Classes

void TypeSystemTsuki::SetOwningModule(tsuki::Decl *decl,
                                      OptionalTsukiModuleID owning_module) {
  if (!decl || !owning_module.HasValue())
    return;

  decl->setFromASTFile();
  decl->setOwningModuleID(owning_module.GetValue());
  decl->setModuleOwnershipKind(tsuki::Decl::ModuleOwnershipKind::Visible);
}

OptionalTsukiModuleID
TypeSystemTsuki::GetOrCreateTsukiModule(llvm::StringRef name,
                                        OptionalTsukiModuleID parent,
                                        bool is_framework, bool is_explicit) {
  // Get the external AST source which holds the modules.
  auto *ast_source = llvm::dyn_cast_or_null<TsukiExternalASTSourceCallbacks>(
      getASTContext().getExternalSource());
  assert(ast_source && "external ast source was lost");
  if (!ast_source)
    return {};

  // Lazily initialize the module map.
  if (!m_header_search_up) {
    m_header_search_opts_up = std::make_unique<tsuki::HeaderSearchOptions>();
    m_header_search_up = std::make_unique<tsuki::HeaderSearch>(
        *m_header_search_opts_up, *m_source_manager_up,
        *m_diagnostics_engine_up, *m_language_options_up,
        m_target_info_up.get());
    m_module_map_up = std::make_unique<tsuki::ModuleMap>(
        *m_source_manager_up, *m_diagnostics_engine_up, *m_language_options_up,
        m_target_info_up.get(), *m_header_search_up);
  }

  // Get or create the module context.
  bool created;
  tsuki::Module *module;
  auto parent_desc = ast_source->getSourceDescriptor(parent.GetValue());
  std::tie(module, created) = m_module_map_up->findOrCreateModule(
      name, parent_desc ? parent_desc->getModuleOrNull() : nullptr,
      is_framework, is_explicit);
  if (!created)
    return ast_source->GetIDForModule(module);

  return ast_source->RegisterModule(module);
}

CompilerType TypeSystemTsuki::CreateRecordType(
    tsuki::DeclContext *decl_ctx, OptionalTsukiModuleID owning_module,
    llvm::StringRef name, int kind, LanguageType language,
    std::optional<TsukiASTMetadata> metadata, bool exports_symbols) {
  ASTContext &ast = getASTContext();

  if (decl_ctx == nullptr)
    decl_ctx = ast.getTranslationUnitDecl();

  if (language == eLanguageTypeObjC ||
      language == eLanguageTypeObjC_plus_plus) {
    bool isInternal = false;
    return CreateObjCClass(name, decl_ctx, owning_module, isInternal, metadata);
  }

  // NOTE: Eventually CXXRecordDecl will be merged back into RecordDecl and
  // we will need to update this code. I was told to currently always use the
  // CXXRecordDecl class since we often don't know from debug information if
  // something is struct or a class, so we default to always use the more
  // complete definition just in case.

  bool has_name = !name.empty();
  CXXRecordDecl *decl = CXXRecordDecl::CreateDeserialized(ast, GlobalDeclID());
  decl->setTagKind(static_cast<TagDecl::TagKind>(kind));
  decl->setDeclContext(decl_ctx);
  if (has_name)
    decl->setDeclName(&ast.Idents.get(name));
  SetOwningModule(decl, owning_module);

  if (!has_name) {
    // In C++ a lambda is also represented as an unnamed class. This is
    // different from an *anonymous class* that the user wrote:
    //
    // struct A {
    //  // anonymous class (GNU/MSVC extension)
    //  struct {
    //    int x;
    //  };
    //  // unnamed class within a class
    //  struct {
    //    int y;
    //  } B;
    // };
    //
    // void f() {
    //    // unammed class outside of a class
    //    struct {
    //      int z;
    //    } C;
    // }
    //
    // Anonymous classes is a GNU/MSVC extension that tsuki supports. It
    // requires the anonymous class be embedded within a class. So the new
    // heuristic verifies this condition.
    if (isa<CXXRecordDecl>(decl_ctx) && exports_symbols)
      decl->setAnonymousStructOrUnion(true);
  }

  if (metadata)
    SetMetadata(decl, *metadata);

  decl->setAccess(AS_public);

  if (decl_ctx)
    decl_ctx->addDecl(decl);

  return GetType(ast.getCanonicalTagType(decl));
}

namespace {
/// Returns the type of the template argument iff the given TemplateArgument
/// should be represented as an NonTypeTemplateParmDecl in the AST. Returns
/// a null QualType otherwise.
QualType GetValueParamType(const tsuki::TemplateArgument &argument) {
  switch (argument.getKind()) {
  case TemplateArgument::Integral:
    return argument.getIntegralType();
  case TemplateArgument::StructuralValue:
    return argument.getStructuralValueType();
  default:
    return {};
  }
}
} // namespace

static TemplateParameterList *CreateTemplateParameterList(
    ASTContext &ast,
    const TypeSystemTsuki::TemplateParameterInfos &template_param_infos,
    llvm::SmallVector<NamedDecl *, 8> &template_param_decls) {
  const bool parameter_pack = false;
  const bool is_typename = false;
  const unsigned depth = 0;
  const size_t num_template_params = template_param_infos.Size();
  DeclContext *const decl_context =
      ast.getTranslationUnitDecl(); // Is this the right decl context?,

  auto const &args = template_param_infos.GetArgs();
  auto const &names = template_param_infos.GetNames();
  for (size_t i = 0; i < num_template_params; ++i) {
    const char *name = names[i];

    IdentifierInfo *identifier_info = nullptr;
    if (name && name[0])
      identifier_info = &ast.Idents.get(name);
    TemplateArgument const &targ = args[i];
    QualType template_param_type = GetValueParamType(targ);
    if (!template_param_type.isNull()) {
      template_param_decls.push_back(NonTypeTemplateParmDecl::Create(
          ast, decl_context, SourceLocation(), SourceLocation(), depth, i,
          identifier_info, template_param_type, parameter_pack,
          ast.getTrivialTypeSourceInfo(template_param_type)));
    } else {
      template_param_decls.push_back(TemplateTypeParmDecl::Create(
          ast, decl_context, SourceLocation(), SourceLocation(), depth, i,
          identifier_info, is_typename, parameter_pack));
    }
  }

  if (template_param_infos.hasParameterPack()) {
    IdentifierInfo *identifier_info = nullptr;
    if (template_param_infos.HasPackName())
      identifier_info = &ast.Idents.get(template_param_infos.GetPackName());
    const bool parameter_pack_true = true;

    QualType template_param_type =
        !template_param_infos.GetParameterPack().IsEmpty()
            ? GetValueParamType(template_param_infos.GetParameterPack().Front())
            : QualType();
    if (!template_param_type.isNull()) {
      template_param_decls.push_back(NonTypeTemplateParmDecl::Create(
          ast, decl_context, SourceLocation(), SourceLocation(), depth,
          num_template_params, identifier_info, template_param_type,
          parameter_pack_true,
          ast.getTrivialTypeSourceInfo(template_param_type)));
    } else {
      template_param_decls.push_back(TemplateTypeParmDecl::Create(
          ast, decl_context, SourceLocation(), SourceLocation(), depth,
          num_template_params, identifier_info, is_typename,
          parameter_pack_true));
    }
  }
  tsuki::Expr *const requires_clause = nullptr; // TODO: Concepts
  TemplateParameterList *template_param_list = TemplateParameterList::Create(
      ast, SourceLocation(), SourceLocation(), template_param_decls,
      SourceLocation(), requires_clause);
  return template_param_list;
}

tsuki::FunctionTemplateDecl *TypeSystemTsuki::CreateFunctionTemplateDecl(
    tsuki::DeclContext *decl_ctx, OptionalTsukiModuleID owning_module,
    tsuki::FunctionDecl *func_decl,
    const TemplateParameterInfos &template_param_infos) {
  //    /// Create a function template node.
  ASTContext &ast = getASTContext();

  llvm::SmallVector<NamedDecl *, 8> template_param_decls;
  TemplateParameterList *template_param_list = CreateTemplateParameterList(
      ast, template_param_infos, template_param_decls);
  FunctionTemplateDecl *func_tmpl_decl =
      FunctionTemplateDecl::CreateDeserialized(ast, GlobalDeclID());
  func_tmpl_decl->setDeclContext(decl_ctx);
  func_tmpl_decl->setLocation(func_decl->getLocation());
  func_tmpl_decl->setDeclName(func_decl->getDeclName());
  func_tmpl_decl->setTemplateParameters(template_param_list);
  func_tmpl_decl->init(func_decl);
  SetOwningModule(func_tmpl_decl, owning_module);

  for (size_t i = 0, template_param_decl_count = template_param_decls.size();
       i < template_param_decl_count; ++i) {
    // TODO: verify which decl context we should put template_param_decls into..
    template_param_decls[i]->setDeclContext(func_decl);
  }
  func_tmpl_decl->setAccess(tsuki::AccessSpecifier::AS_public);

  return func_tmpl_decl;
}

void TypeSystemTsuki::CreateFunctionTemplateSpecializationInfo(
    FunctionDecl *func_decl, tsuki::FunctionTemplateDecl *func_tmpl_decl,
    const TemplateParameterInfos &infos) {
  TemplateArgumentList *template_args_ptr = TemplateArgumentList::CreateCopy(
      func_decl->getASTContext(), infos.GetArgs());

  func_decl->setFunctionTemplateSpecialization(func_tmpl_decl,
                                               template_args_ptr, nullptr);
}

/// Returns true if the given template parameter can represent the given value.
/// For example, `typename T` can represent `int` but not integral values such
/// as `int I = 3`.
static bool TemplateParameterAllowsValue(NamedDecl *param,
                                         const TemplateArgument &value) {
  if (llvm::isa<TemplateTypeParmDecl>(param)) {
    // Compare the argument kind, i.e. ensure that <typename> != <int>.
    if (value.getKind() != TemplateArgument::Type)
      return false;
  } else if (auto *type_param =
                 llvm::dyn_cast<NonTypeTemplateParmDecl>(param)) {
    // Compare the argument kind, i.e. ensure that <typename> != <int>.
    QualType value_param_type = GetValueParamType(value);
    if (value_param_type.isNull())
      return false;

    // Compare the integral type, i.e. ensure that <int> != <char>.
    if (type_param->getType() != value_param_type)
      return false;
  } else {
    // There is no way to create other parameter decls at the moment, so we
    // can't reach this case during normal LLDB usage. Log that this happened
    // and assert.
    Log *log = GetLog(LLDBLog::Expressions);
    LLDB_LOG(log,
             "Don't know how to compare template parameter to passed"
             " value. Decl kind of parameter is: {0}",
             param->getDeclKindName());
    lldbassert(false && "Can't compare this TemplateParmDecl subclass");
    // In release builds just fall back to marking the parameter as not
    // accepting the value so that we don't try to fit an instantiation to a
    // template that doesn't fit. E.g., avoid that `S<1>` is being connected to
    // `template<typename T> struct S;`.
    return false;
  }
  return true;
}

/// Returns true if the given class template declaration could produce an
/// instantiation with the specified values.
/// For example, `<typename T>` allows the arguments `float`, but not for
/// example `bool, float` or `3` (as an integer parameter value).
static bool ClassTemplateAllowsToInstantiationArgs(
    ClassTemplateDecl *class_template_decl,
    const TypeSystemTsuki::TemplateParameterInfos &instantiation_values) {

  TemplateParameterList &params = *class_template_decl->getTemplateParameters();

  // Save some work by iterating only once over the found parameters and
  // calculate the information related to parameter packs.

  // Contains the first pack parameter (or non if there are none).
  std::optional<NamedDecl *> pack_parameter;
  // Contains the number of non-pack parameters.
  size_t non_pack_params = params.size();
  for (size_t i = 0; i < params.size(); ++i) {
    NamedDecl *param = params.getParam(i);
    if (param->isParameterPack()) {
      pack_parameter = param;
      non_pack_params = i;
      break;
    }
  }

  // The found template needs to have compatible non-pack template arguments.
  // E.g., ensure that <typename, typename> != <typename>.
  // The pack parameters are compared later.
  if (non_pack_params != instantiation_values.Size())
    return false;

  // Ensure that <typename...> != <typename>.
  if (pack_parameter.has_value() != instantiation_values.hasParameterPack())
    return false;

  // Compare the first pack parameter that was found with the first pack
  // parameter value. The special case of having an empty parameter pack value
  // always fits to a pack parameter.
  // E.g., ensure that <int...> != <typename...>.
  if (pack_parameter && !instantiation_values.GetParameterPack().IsEmpty() &&
      !TemplateParameterAllowsValue(
          *pack_parameter, instantiation_values.GetParameterPack().Front()))
    return false;

  // Compare all the non-pack parameters now.
  // E.g., ensure that <int> != <long>.
  for (const auto pair :
       llvm::zip_first(instantiation_values.GetArgs(), params)) {
    const TemplateArgument &passed_arg = std::get<0>(pair);
    NamedDecl *found_param = std::get<1>(pair);
    if (!TemplateParameterAllowsValue(found_param, passed_arg))
      return false;
  }

  return class_template_decl;
}

ClassTemplateDecl *TypeSystemTsuki::CreateClassTemplateDecl(
    DeclContext *decl_ctx, OptionalTsukiModuleID owning_module,
    llvm::StringRef class_name, int kind,
    const TemplateParameterInfos &template_param_infos) {
  ASTContext &ast = getASTContext();

  ClassTemplateDecl *class_template_decl = nullptr;
  if (decl_ctx == nullptr)
    decl_ctx = ast.getTranslationUnitDecl();

  IdentifierInfo &identifier_info = ast.Idents.get(class_name);
  DeclarationName decl_name(&identifier_info);

  // Search the AST for an existing ClassTemplateDecl that could be reused.
  tsuki::DeclContext::lookup_result result = decl_ctx->lookup(decl_name);
  for (NamedDecl *decl : result) {
    class_template_decl = dyn_cast<tsuki::ClassTemplateDecl>(decl);
    if (!class_template_decl)
      continue;
    // The class template has to be able to represents the instantiation
    // values we received. Without this we might end up putting an instantiation
    // with arguments such as <int, int> to a template such as:
    //     template<typename T> struct S;
    // Connecting the instantiation to an incompatible template could cause
    // problems later on.
    if (!ClassTemplateAllowsToInstantiationArgs(class_template_decl,
                                                template_param_infos))
      continue;
    return class_template_decl;
  }

  llvm::SmallVector<NamedDecl *, 8> template_param_decls;

  TemplateParameterList *template_param_list = CreateTemplateParameterList(
      ast, template_param_infos, template_param_decls);

  CXXRecordDecl *template_cxx_decl =
      CXXRecordDecl::CreateDeserialized(ast, GlobalDeclID());
  template_cxx_decl->setTagKind(static_cast<TagDecl::TagKind>(kind));
  // What decl context do we use here? TU? The actual decl context?
  template_cxx_decl->setDeclContext(decl_ctx);
  template_cxx_decl->setDeclName(decl_name);
  SetOwningModule(template_cxx_decl, owning_module);

  for (size_t i = 0, template_param_decl_count = template_param_decls.size();
       i < template_param_decl_count; ++i) {
    template_param_decls[i]->setDeclContext(template_cxx_decl);
  }

  // With templated classes, we say that a class is templated with
  // specializations, but that the bare class has no functions.
  // template_cxx_decl->startDefinition();
  // template_cxx_decl->completeDefinition();

  class_template_decl =
      ClassTemplateDecl::CreateDeserialized(ast, GlobalDeclID());
  // What decl context do we use here? TU? The actual decl context?
  class_template_decl->setDeclContext(decl_ctx);
  class_template_decl->setDeclName(decl_name);
  class_template_decl->setTemplateParameters(template_param_list);
  class_template_decl->init(template_cxx_decl);
  template_cxx_decl->setDescribedClassTemplate(class_template_decl);
  SetOwningModule(class_template_decl, owning_module);

  class_template_decl->setAccess(AS_public);

  decl_ctx->addDecl(class_template_decl);

  VerifyDecl(class_template_decl);

  return class_template_decl;
}

TemplateTemplateParmDecl *
TypeSystemTsuki::CreateTemplateTemplateParmDecl(const char *template_name) {
  ASTContext &ast = getASTContext();

  auto *decl_ctx = ast.getTranslationUnitDecl();

  IdentifierInfo &identifier_info = ast.Idents.get(template_name);
  llvm::SmallVector<NamedDecl *, 8> template_param_decls;

  TypeSystemTsuki::TemplateParameterInfos template_param_infos;
  template_param_infos.SetParameterPack(
      std::make_unique<TemplateParameterInfos>());
  TemplateParameterList *template_param_list = CreateTemplateParameterList(
      ast, template_param_infos, template_param_decls);

  // LLDB needs to create those decls only to be able to display a
  // type that includes a template template argument. Only the name matters for
  // this purpose, so we use dummy values for the other characteristics of the
  // type.
  return TemplateTemplateParmDecl::Create(
      ast, decl_ctx, SourceLocation(),
      /*Depth*/ 0, /*Position*/ 0,
      /*IsParameterPack=*/false, &identifier_info,
      TemplateNameKind::TNK_Type_template, /*DeclaredWithTypename=*/true,
      template_param_list);
}

ClassTemplateSpecializationDecl *
TypeSystemTsuki::CreateClassTemplateSpecializationDecl(
    DeclContext *decl_ctx, OptionalTsukiModuleID owning_module,
    ClassTemplateDecl *class_template_decl, int kind,
    const TemplateParameterInfos &template_param_infos) {
  ASTContext &ast = getASTContext();
  llvm::SmallVector<tsuki::TemplateArgument, 2> args(
      template_param_infos.Size() +
      (template_param_infos.hasParameterPack() ? 1 : 0));

  auto const &orig_args = template_param_infos.GetArgs();
  std::copy(orig_args.begin(), orig_args.end(), args.begin());
  if (template_param_infos.hasParameterPack()) {
    args[args.size() - 1] = TemplateArgument::CreatePackCopy(
        ast, template_param_infos.GetParameterPackArgs());
  }
  ClassTemplateSpecializationDecl *class_template_specialization_decl =
      ClassTemplateSpecializationDecl::CreateDeserialized(ast, GlobalDeclID());
  class_template_specialization_decl->setTagKind(
      static_cast<TagDecl::TagKind>(kind));
  class_template_specialization_decl->setDeclContext(decl_ctx);
  class_template_specialization_decl->setInstantiationOf(class_template_decl);
  class_template_specialization_decl->setTemplateArgs(
      TemplateArgumentList::CreateCopy(ast, args));
  void *insert_pos = nullptr;
  if (class_template_decl->findSpecialization(args, insert_pos))
    return nullptr;
  class_template_decl->AddSpecialization(class_template_specialization_decl,
                                         insert_pos);
  class_template_specialization_decl->setDeclName(
      class_template_decl->getDeclName());

  // FIXME: set to fixed value for now so it's not uninitialized.
  // One way to determine StrictPackMatch would be
  // Sema::CheckTemplateTemplateArgument.
  class_template_specialization_decl->setStrictPackMatch(false);

  SetOwningModule(class_template_specialization_decl, owning_module);
  decl_ctx->addDecl(class_template_specialization_decl);

  class_template_specialization_decl->setSpecializationKind(
      TSK_ExplicitSpecialization);

  return class_template_specialization_decl;
}

CompilerType TypeSystemTsuki::CreateClassTemplateSpecializationType(
    ClassTemplateSpecializationDecl *class_template_specialization_decl) {
  if (class_template_specialization_decl) {
    ASTContext &ast = getASTContext();
    return GetType(ast.getCanonicalTagType(class_template_specialization_decl));
  }
  return CompilerType();
}

static inline bool check_op_param(bool is_method,
                                  tsuki::OverloadedOperatorKind op_kind,
                                  bool unary, bool binary,
                                  uint32_t num_params) {
  // Special-case call since it can take any number of operands
  if (op_kind == OO_Call)
    return true;

  // The parameter count doesn't include "this"
  if (is_method)
    ++num_params;
  if (num_params == 1)
    return unary;
  if (num_params == 2)
    return binary;
  else
    return false;
}

bool TypeSystemTsuki::CheckOverloadedOperatorKindParameterCount(
    bool is_method, tsuki::OverloadedOperatorKind op_kind,
    uint32_t num_params) {
  switch (op_kind) {
  default:
    break;
  // C++ standard allows any number of arguments to new/delete
  case OO_New:
  case OO_Array_New:
  case OO_Delete:
  case OO_Array_Delete:
    return true;
  }

#define OVERLOADED_OPERATOR(Name, Spelling, Token, Unary, Binary, MemberOnly)  \
  case OO_##Name:                                                              \
    return check_op_param(is_method, op_kind, Unary, Binary, num_params);
  switch (op_kind) {
#include "tsuki/Basic/OperatorKinds.def"
  default:
    break;
  }
  return false;
}

bool TypeSystemTsuki::FieldIsBitfield(FieldDecl *field,
                                      uint32_t &bitfield_bit_size) {
  ASTContext &ast = getASTContext();
  if (field == nullptr)
    return false;

  if (field->isBitField()) {
    Expr *bit_width_expr = field->getBitWidth();
    if (bit_width_expr) {
      if (std::optional<llvm::APSInt> bit_width_apsint =
              bit_width_expr->getIntegerConstantExpr(ast)) {
        bitfield_bit_size = bit_width_apsint->getLimitedValue(UINT32_MAX);
        return true;
      }
    }
  }
  return false;
}

bool TypeSystemTsuki::RecordHasFields(const RecordDecl *record_decl) {
  if (record_decl == nullptr)
    return false;

  if (!record_decl->field_empty())
    return true;

  // No fields, lets check this is a CXX record and check the base classes
  const CXXRecordDecl *cxx_record_decl = dyn_cast<CXXRecordDecl>(record_decl);
  if (cxx_record_decl) {
    CXXRecordDecl::base_class_const_iterator base_class, base_class_end;
    for (base_class = cxx_record_decl->bases_begin(),
        base_class_end = cxx_record_decl->bases_end();
         base_class != base_class_end; ++base_class) {
      assert(record_decl != base_class->getType()->getAsCXXRecordDecl() &&
             "Base can't inherit from itself.");
      if (RecordHasFields(base_class->getType()->getAsCXXRecordDecl()))
        return true;
    }
  }

  // We always want forcefully completed types to show up so we can print a
  // message in the summary that indicates that the type is incomplete.
  // This will help users know when they are running into issues with
  // -flimit-debug-info instead of just seeing nothing if this is a base class
  // (since we were hiding empty base classes), or nothing when you turn open
  // an valiable whose type was incomplete.
  if (std::optional<TsukiASTMetadata> meta_data = GetMetadata(record_decl);
      meta_data && meta_data->IsForcefullyCompleted())
    return true;

  return false;
}

#pragma mark Objective-C Classes

CompilerType TypeSystemTsuki::CreateObjCClass(
    llvm::StringRef name, tsuki::DeclContext *decl_ctx,
    OptionalTsukiModuleID owning_module, bool isInternal,
    std::optional<TsukiASTMetadata> metadata) {
  ASTContext &ast = getASTContext();
  assert(!name.empty());
  if (!decl_ctx)
    decl_ctx = ast.getTranslationUnitDecl();

  ObjCInterfaceDecl *decl =
      ObjCInterfaceDecl::CreateDeserialized(ast, GlobalDeclID());
  decl->setDeclContext(decl_ctx);
  decl->setDeclName(&ast.Idents.get(name));
  decl->setImplicit(isInternal);
  SetOwningModule(decl, owning_module);

  if (metadata)
    SetMetadata(decl, *metadata);

  return GetType(ast.getObjCInterfaceType(decl));
}

bool TypeSystemTsuki::BaseSpecifierIsEmpty(const CXXBaseSpecifier *b) {
  return !TypeSystemTsuki::RecordHasFields(b->getType()->getAsCXXRecordDecl());
}

uint32_t
TypeSystemTsuki::GetNumBaseClasses(const CXXRecordDecl *cxx_record_decl,
                                   bool omit_empty_base_classes) {
  uint32_t num_bases = 0;
  if (cxx_record_decl) {
    if (omit_empty_base_classes) {
      CXXRecordDecl::base_class_const_iterator base_class, base_class_end;
      for (base_class = cxx_record_decl->bases_begin(),
          base_class_end = cxx_record_decl->bases_end();
           base_class != base_class_end; ++base_class) {
        // Skip empty base classes
        if (BaseSpecifierIsEmpty(base_class))
          continue;
        ++num_bases;
      }
    } else
      num_bases = cxx_record_decl->getNumBases();
  }
  return num_bases;
}

#pragma mark Namespace Declarations

NamespaceDecl *TypeSystemTsuki::GetUniqueNamespaceDeclaration(
    const char *name, tsuki::DeclContext *decl_ctx,
    OptionalTsukiModuleID owning_module, bool is_inline) {
  NamespaceDecl *namespace_decl = nullptr;
  ASTContext &ast = getASTContext();
  TranslationUnitDecl *translation_unit_decl = ast.getTranslationUnitDecl();
  if (!decl_ctx)
    decl_ctx = translation_unit_decl;

  if (name) {
    IdentifierInfo &identifier_info = ast.Idents.get(name);
    DeclarationName decl_name(&identifier_info);
    tsuki::DeclContext::lookup_result result = decl_ctx->lookup(decl_name);
    for (NamedDecl *decl : result) {
      namespace_decl = dyn_cast<tsuki::NamespaceDecl>(decl);
      if (namespace_decl)
        return namespace_decl;
    }

    namespace_decl = NamespaceDecl::Create(ast, decl_ctx, is_inline,
                                           SourceLocation(), SourceLocation(),
                                           &identifier_info, nullptr, false);

    decl_ctx->addDecl(namespace_decl);
  } else {
    if (decl_ctx == translation_unit_decl) {
      namespace_decl = translation_unit_decl->getAnonymousNamespace();
      if (namespace_decl)
        return namespace_decl;

      namespace_decl =
          NamespaceDecl::Create(ast, decl_ctx, false, SourceLocation(),
                                SourceLocation(), nullptr, nullptr, false);
      translation_unit_decl->setAnonymousNamespace(namespace_decl);
      translation_unit_decl->addDecl(namespace_decl);
      assert(namespace_decl == translation_unit_decl->getAnonymousNamespace());
    } else {
      NamespaceDecl *parent_namespace_decl = cast<NamespaceDecl>(decl_ctx);
      if (parent_namespace_decl) {
        namespace_decl = parent_namespace_decl->getAnonymousNamespace();
        if (namespace_decl)
          return namespace_decl;
        namespace_decl =
            NamespaceDecl::Create(ast, decl_ctx, false, SourceLocation(),
                                  SourceLocation(), nullptr, nullptr, false);
        parent_namespace_decl->setAnonymousNamespace(namespace_decl);
        parent_namespace_decl->addDecl(namespace_decl);
        assert(namespace_decl ==
               parent_namespace_decl->getAnonymousNamespace());
      } else {
        assert(false && "GetUniqueNamespaceDeclaration called with no name and "
                        "no namespace as decl_ctx");
      }
    }
  }
  // Note: namespaces can span multiple modules, so perhaps this isn't a good
  // idea.
  SetOwningModule(namespace_decl, owning_module);

  VerifyDecl(namespace_decl);
  return namespace_decl;
}

tsuki::BlockDecl *
TypeSystemTsuki::CreateBlockDeclaration(tsuki::DeclContext *ctx,
                                        OptionalTsukiModuleID owning_module) {
  if (ctx) {
    tsuki::BlockDecl *decl =
        tsuki::BlockDecl::CreateDeserialized(getASTContext(), GlobalDeclID());
    decl->setDeclContext(ctx);
    ctx->addDecl(decl);
    SetOwningModule(decl, owning_module);
    return decl;
  }
  return nullptr;
}

tsuki::DeclContext *FindLCABetweenDecls(tsuki::DeclContext *left,
                                        tsuki::DeclContext *right,
                                        tsuki::DeclContext *root) {
  if (root == nullptr)
    return nullptr;

  std::set<tsuki::DeclContext *> path_left;
  for (tsuki::DeclContext *d = left; d != nullptr; d = d->getParent())
    path_left.insert(d);

  for (tsuki::DeclContext *d = right; d != nullptr; d = d->getParent())
    if (path_left.find(d) != path_left.end())
      return d;

  return nullptr;
}

tsuki::UsingDirectiveDecl *TypeSystemTsuki::CreateUsingDirectiveDeclaration(
    tsuki::DeclContext *decl_ctx, OptionalTsukiModuleID owning_module,
    tsuki::NamespaceDecl *ns_decl) {
  if (decl_ctx && ns_decl) {
    auto *translation_unit = getASTContext().getTranslationUnitDecl();
    tsuki::UsingDirectiveDecl *using_decl = tsuki::UsingDirectiveDecl::Create(
          getASTContext(), decl_ctx, tsuki::SourceLocation(),
          tsuki::SourceLocation(), tsuki::NestedNameSpecifierLoc(),
          tsuki::SourceLocation(), ns_decl,
          FindLCABetweenDecls(decl_ctx, ns_decl,
                              translation_unit));
      decl_ctx->addDecl(using_decl);
      SetOwningModule(using_decl, owning_module);
      return using_decl;
  }
  return nullptr;
}

tsuki::UsingDecl *
TypeSystemTsuki::CreateUsingDeclaration(tsuki::DeclContext *current_decl_ctx,
                                        OptionalTsukiModuleID owning_module,
                                        tsuki::NamedDecl *target) {
  if (current_decl_ctx && target) {
    tsuki::UsingDecl *using_decl = tsuki::UsingDecl::Create(
        getASTContext(), current_decl_ctx, tsuki::SourceLocation(),
        tsuki::NestedNameSpecifierLoc(), tsuki::DeclarationNameInfo(), false);
    SetOwningModule(using_decl, owning_module);
    tsuki::UsingShadowDecl *shadow_decl = tsuki::UsingShadowDecl::Create(
        getASTContext(), current_decl_ctx, tsuki::SourceLocation(),
        target->getDeclName(), using_decl, target);
    SetOwningModule(shadow_decl, owning_module);
    using_decl->addShadowDecl(shadow_decl);
    current_decl_ctx->addDecl(using_decl);
    return using_decl;
  }
  return nullptr;
}

tsuki::VarDecl *TypeSystemTsuki::CreateVariableDeclaration(
    tsuki::DeclContext *decl_context, OptionalTsukiModuleID owning_module,
    const char *name, tsuki::QualType type) {
  if (decl_context) {
    tsuki::VarDecl *var_decl =
        tsuki::VarDecl::CreateDeserialized(getASTContext(), GlobalDeclID());
    var_decl->setDeclContext(decl_context);
    if (name && name[0])
      var_decl->setDeclName(&getASTContext().Idents.getOwn(name));
    var_decl->setType(type);
    SetOwningModule(var_decl, owning_module);
    var_decl->setAccess(tsuki::AS_public);
    decl_context->addDecl(var_decl);
    return var_decl;
  }
  return nullptr;
}

lldb::opaque_compiler_type_t
TypeSystemTsuki::GetOpaqueCompilerType(tsuki::ASTContext *ast,
                                       lldb::BasicType basic_type) {
  switch (basic_type) {
  case eBasicTypeVoid:
    return ast->VoidTy.getAsOpaquePtr();
  case eBasicTypeChar:
    return ast->CharTy.getAsOpaquePtr();
  case eBasicTypeSignedChar:
    return ast->SignedCharTy.getAsOpaquePtr();
  case eBasicTypeUnsignedChar:
    return ast->UnsignedCharTy.getAsOpaquePtr();
  case eBasicTypeWChar:
    return ast->getWCharType().getAsOpaquePtr();
  case eBasicTypeSignedWChar:
    return ast->getSignedWCharType().getAsOpaquePtr();
  case eBasicTypeUnsignedWChar:
    return ast->getUnsignedWCharType().getAsOpaquePtr();
  case eBasicTypeChar8:
    return ast->Char8Ty.getAsOpaquePtr();
  case eBasicTypeChar16:
    return ast->Char16Ty.getAsOpaquePtr();
  case eBasicTypeChar32:
    return ast->Char32Ty.getAsOpaquePtr();
  case eBasicTypeShort:
    return ast->ShortTy.getAsOpaquePtr();
  case eBasicTypeUnsignedShort:
    return ast->UnsignedShortTy.getAsOpaquePtr();
  case eBasicTypeInt:
    return ast->IntTy.getAsOpaquePtr();
  case eBasicTypeUnsignedInt:
    return ast->UnsignedIntTy.getAsOpaquePtr();
  case eBasicTypeLong:
    return ast->LongTy.getAsOpaquePtr();
  case eBasicTypeUnsignedLong:
    return ast->UnsignedLongTy.getAsOpaquePtr();
  case eBasicTypeLongLong:
    return ast->LongLongTy.getAsOpaquePtr();
  case eBasicTypeUnsignedLongLong:
    return ast->UnsignedLongLongTy.getAsOpaquePtr();
  case eBasicTypeInt128:
    return ast->Int128Ty.getAsOpaquePtr();
  case eBasicTypeUnsignedInt128:
    return ast->UnsignedInt128Ty.getAsOpaquePtr();
  case eBasicTypeBool:
    return ast->BoolTy.getAsOpaquePtr();
  case eBasicTypeHalf:
    return ast->HalfTy.getAsOpaquePtr();
  case eBasicTypeFloat:
    return ast->FloatTy.getAsOpaquePtr();
  case eBasicTypeDouble:
    return ast->DoubleTy.getAsOpaquePtr();
  case eBasicTypeLongDouble:
    return ast->LongDoubleTy.getAsOpaquePtr();
  case eBasicTypeFloat128:
    return ast->Float128Ty.getAsOpaquePtr();
  case eBasicTypeFloatComplex:
    return ast->getComplexType(ast->FloatTy).getAsOpaquePtr();
  case eBasicTypeDoubleComplex:
    return ast->getComplexType(ast->DoubleTy).getAsOpaquePtr();
  case eBasicTypeLongDoubleComplex:
    return ast->getComplexType(ast->LongDoubleTy).getAsOpaquePtr();
  case eBasicTypeObjCID:
    return ast->getObjCIdType().getAsOpaquePtr();
  case eBasicTypeObjCClass:
    return ast->getObjCClassType().getAsOpaquePtr();
  case eBasicTypeObjCSel:
    return ast->getObjCSelType().getAsOpaquePtr();
  case eBasicTypeNullPtr:
    return ast->NullPtrTy.getAsOpaquePtr();
  default:
    return nullptr;
  }
}

#pragma mark Function Types

tsuki::DeclarationName
TypeSystemTsuki::GetDeclarationName(llvm::StringRef name,
                                    const CompilerType &function_tsuki_type) {
  tsuki::OverloadedOperatorKind op_kind = tsuki::NUM_OVERLOADED_OPERATORS;
  if (!IsOperator(name, op_kind) || op_kind == tsuki::NUM_OVERLOADED_OPERATORS)
    return DeclarationName(&getASTContext().Idents.get(
        name)); // Not operator, but a regular function.

  // Check the number of operator parameters. Sometimes we have seen bad DWARF
  // that doesn't correctly describe operators and if we try to create a method
  // and add it to the class, tsuki will assert and crash, so we need to make
  // sure things are acceptable.
  tsuki::QualType method_qual_type(TsukiUtil::GetQualType(function_tsuki_type));
  const tsuki::FunctionProtoType *function_type =
      llvm::dyn_cast<tsuki::FunctionProtoType>(method_qual_type.getTypePtr());
  if (function_type == nullptr)
    return tsuki::DeclarationName();

  const bool is_method = false;
  const unsigned int num_params = function_type->getNumParams();
  if (!TypeSystemTsuki::CheckOverloadedOperatorKindParameterCount(
          is_method, op_kind, num_params))
    return tsuki::DeclarationName();

  return getASTContext().DeclarationNames.getCXXOperatorName(op_kind);
}

PrintingPolicy TypeSystemTsuki::GetTypePrintingPolicy() {
  tsuki::PrintingPolicy printing_policy(getASTContext().getPrintingPolicy());
  printing_policy.SuppressTagKeyword = true;
  // Inline namespaces are important for some type formatters (e.g., libc++
  // and libstdc++ are differentiated by their inline namespaces).
  printing_policy.SuppressInlineNamespace =
      llvm::to_underlying(PrintingPolicy::SuppressInlineNamespaceMode::None);
  printing_policy.SuppressUnwrittenScope = false;
  // Default arguments are also always important for type formatters. Otherwise
  // we would need to always specify two type names for the setups where we do
  // know the default arguments and where we don't know default arguments.
  //
  // For example, without this we would need to have formatters for both:
  //   std::basic_string<char>
  // and
  //   std::basic_string<char, std::char_traits<char>, std::allocator<char> >
  // to support setups where LLDB was able to reconstruct default arguments
  // (and we then would have suppressed them from the type name) and also setups
  // where LLDB wasn't able to reconstruct the default arguments.
  printing_policy.SuppressDefaultTemplateArgs = false;
  return printing_policy;
}

std::string TypeSystemTsuki::GetTypeNameForDecl(const NamedDecl *named_decl,
                                                bool qualified) {
  tsuki::PrintingPolicy printing_policy = GetTypePrintingPolicy();
  std::string result;
  llvm::raw_string_ostream os(result);
  named_decl->getNameForDiagnostic(os, printing_policy, qualified);
  return result;
}

FunctionDecl *TypeSystemTsuki::CreateFunctionDeclaration(
    tsuki::DeclContext *decl_ctx, OptionalTsukiModuleID owning_module,
    llvm::StringRef name, const CompilerType &function_tsuki_type,
    tsuki::StorageClass storage, bool is_inline, llvm::StringRef asm_label) {
  FunctionDecl *func_decl = nullptr;
  ASTContext &ast = getASTContext();
  if (!decl_ctx)
    decl_ctx = ast.getTranslationUnitDecl();

  const bool hasWrittenPrototype = true;
  const bool isConstexprSpecified = false;

  tsuki::DeclarationName declarationName =
      GetDeclarationName(name, function_tsuki_type);
  func_decl = FunctionDecl::CreateDeserialized(ast, GlobalDeclID());
  func_decl->setDeclContext(decl_ctx);
  func_decl->setDeclName(declarationName);
  func_decl->setType(TsukiUtil::GetQualType(function_tsuki_type));
  func_decl->setStorageClass(storage);
  func_decl->setInlineSpecified(is_inline);
  func_decl->setHasWrittenPrototype(hasWrittenPrototype);
  func_decl->setConstexprKind(isConstexprSpecified
                                  ? ConstexprSpecKind::Constexpr
                                  : ConstexprSpecKind::Unspecified);

  // Attach an asm(<mangled_name>) label to the FunctionDecl.
  // This ensures that tsuki::CodeGen emits function calls
  // using symbols that are mangled according to the DW_AT_linkage_name.
  // If we didn't do this, the external symbols wouldn't exactly
  // match the mangled name LLDB knows about and the IRExecutionUnit
  // would have to fall back to searching object files for
  // approximately matching function names. The motivating
  // example is generating calls to ABI-tagged template functions.
  // This is done separately for member functions in
  // AddMethodToCXXRecordType.
  if (!asm_label.empty())
    func_decl->addAttr(tsuki::AsmLabelAttr::CreateImplicit(ast, asm_label));

  SetOwningModule(func_decl, owning_module);
  decl_ctx->addDecl(func_decl);

  VerifyDecl(func_decl);

  return func_decl;
}

CompilerType TypeSystemTsuki::CreateFunctionType(
    const CompilerType &result_type, llvm::ArrayRef<CompilerType> args,
    bool is_variadic, unsigned type_quals, tsuki::CallingConv cc,
    tsuki::RefQualifierKind ref_qual) {
  if (!result_type || !TsukiUtil::IsTsukiType(result_type))
    return CompilerType(); // invalid return type

  std::vector<QualType> qual_type_args;
  // Verify that all arguments are valid and the right type
  for (const auto &arg : args) {
    if (arg) {
      // Make sure we have a tsuki type in args[i] and not a type from another
      // language whose name might match
      const bool is_tsuki_type = TsukiUtil::IsTsukiType(arg);
      lldbassert(is_tsuki_type);
      if (is_tsuki_type)
        qual_type_args.push_back(TsukiUtil::GetQualType(arg));
      else
        return CompilerType(); //  invalid argument type (must be a tsuki type)
    } else
      return CompilerType(); // invalid argument type (empty)
  }

  // TODO: Detect calling convention in DWARF?
  FunctionProtoType::ExtProtoInfo proto_info;
  proto_info.ExtInfo = cc;
  proto_info.Variadic = is_variadic;
  proto_info.ExceptionSpec = EST_None;
  proto_info.TypeQuals = tsuki::Qualifiers::fromFastMask(type_quals);
  proto_info.RefQualifier = ref_qual;

  return GetType(getASTContext().getFunctionType(
      TsukiUtil::GetQualType(result_type), qual_type_args, proto_info));
}

ParmVarDecl *TypeSystemTsuki::CreateParameterDeclaration(
    tsuki::DeclContext *decl_ctx, OptionalTsukiModuleID owning_module,
    const char *name, const CompilerType &param_type, int storage,
    bool add_decl) {
  ASTContext &ast = getASTContext();
  auto *decl = ParmVarDecl::CreateDeserialized(ast, GlobalDeclID());
  decl->setDeclContext(decl_ctx);
  if (name && name[0])
    decl->setDeclName(&ast.Idents.get(name));
  decl->setType(TsukiUtil::GetQualType(param_type));
  decl->setStorageClass(static_cast<tsuki::StorageClass>(storage));
  SetOwningModule(decl, owning_module);
  if (add_decl)
    decl_ctx->addDecl(decl);

  return decl;
}

CompilerType
TypeSystemTsuki::CreateBlockPointerType(const CompilerType &function_type) {
  QualType block_type = m_ast_up->getBlockPointerType(
      tsuki::QualType::getFromOpaquePtr(function_type.GetOpaqueQualType()));

  return GetType(block_type);
}

#pragma mark Array Types

CompilerType
TypeSystemTsuki::CreateArrayType(const CompilerType &element_type,
                                 std::optional<size_t> element_count,
                                 bool is_vector) {
  if (!element_type.IsValid())
    return {};

  ASTContext &ast = getASTContext();

  // Unknown number of elements; this is an incomplete array
  // (e.g., variable length array with non-constant bounds, or
  // a flexible array member).
  if (!element_count)
    return GetType(
        ast.getIncompleteArrayType(TsukiUtil::GetQualType(element_type),
                                   tsuki::ArraySizeModifier::Normal, 0));

  if (is_vector)
    return GetType(ast.getExtVectorType(TsukiUtil::GetQualType(element_type),
                                        *element_count));

  llvm::APInt ap_element_count(64, *element_count);
  return GetType(ast.getConstantArrayType(TsukiUtil::GetQualType(element_type),
                                          ap_element_count, nullptr,
                                          tsuki::ArraySizeModifier::Normal, 0));
}

CompilerType TypeSystemTsuki::CreateStructForIdentifier(
    llvm::StringRef type_name,
    const std::initializer_list<std::pair<const char *, CompilerType>>
        &type_fields,
    bool packed) {
  CompilerType type;
  if (!type_name.empty() && (type = GetTypeForIdentifier<tsuki::CXXRecordDecl>(
                                 getASTContext(), type_name))
                                .IsValid()) {
    lldbassert(0 && "Trying to create a type for an existing name");
    return type;
  }

  type = CreateRecordType(nullptr, OptionalTsukiModuleID(), type_name,
                          llvm::to_underlying(tsuki::TagTypeKind::Struct),
                          lldb::eLanguageTypeC);
  StartTagDeclarationDefinition(type);
  for (const auto &field : type_fields)
    AddFieldToRecordType(type, field.first, field.second, 0);
  if (packed)
    SetIsPacked(type);
  CompleteTagDeclarationDefinition(type);
  return type;
}

CompilerType TypeSystemTsuki::GetOrCreateStructForIdentifier(
    llvm::StringRef type_name,
    const std::initializer_list<std::pair<const char *, CompilerType>>
        &type_fields,
    bool packed) {
  CompilerType type;
  if ((type = GetTypeForIdentifier<tsuki::CXXRecordDecl>(getASTContext(),
                                                         type_name))
          .IsValid())
    return type;

  return CreateStructForIdentifier(type_name, type_fields, packed);
}

#pragma mark Enumeration Types

CompilerType TypeSystemTsuki::CreateEnumerationType(
    llvm::StringRef name, tsuki::DeclContext *decl_ctx,
    OptionalTsukiModuleID owning_module, const Declaration &decl,
    const CompilerType &integer_tsuki_type, bool is_scoped,
    std::optional<tsuki::EnumExtensibilityAttr::Kind> enum_kind) {
  // TODO: Do something intelligent with the Declaration object passed in
  // like maybe filling in the SourceLocation with it...
  ASTContext &ast = getASTContext();

  // TODO: ask about these...
  //    const bool IsFixed = false;
  EnumDecl *enum_decl = EnumDecl::CreateDeserialized(ast, GlobalDeclID());
  enum_decl->setDeclContext(decl_ctx);
  if (!name.empty())
    enum_decl->setDeclName(&ast.Idents.get(name));
  enum_decl->setScoped(is_scoped);
  enum_decl->setScopedUsingClassTag(is_scoped);
  enum_decl->setFixed(false);
  SetOwningModule(enum_decl, owning_module);
  if (decl_ctx)
    decl_ctx->addDecl(enum_decl);

  if (enum_kind)
    enum_decl->addAttr(
        tsuki::EnumExtensibilityAttr::CreateImplicit(ast, *enum_kind));

  // TODO: check if we should be setting the promotion type too?
  enum_decl->setIntegerType(TsukiUtil::GetQualType(integer_tsuki_type));

  enum_decl->setAccess(AS_public);

  return GetType(ast.getCanonicalTagType(enum_decl));
}

CompilerType TypeSystemTsuki::GetIntTypeFromBitSize(size_t bit_size,
                                                    bool is_signed) {
  tsuki::ASTContext &ast = getASTContext();

  if (!ast.VoidPtrTy)
    return {};

  if (is_signed) {
    if (bit_size == ast.getTypeSize(ast.SignedCharTy))
      return GetType(ast.SignedCharTy);

    if (bit_size == ast.getTypeSize(ast.ShortTy))
      return GetType(ast.ShortTy);

    if (bit_size == ast.getTypeSize(ast.IntTy))
      return GetType(ast.IntTy);

    if (bit_size == ast.getTypeSize(ast.LongTy))
      return GetType(ast.LongTy);

    if (bit_size == ast.getTypeSize(ast.LongLongTy))
      return GetType(ast.LongLongTy);

    if (bit_size == ast.getTypeSize(ast.Int128Ty))
      return GetType(ast.Int128Ty);
  } else {
    if (bit_size == ast.getTypeSize(ast.UnsignedCharTy))
      return GetType(ast.UnsignedCharTy);

    if (bit_size == ast.getTypeSize(ast.UnsignedShortTy))
      return GetType(ast.UnsignedShortTy);

    if (bit_size == ast.getTypeSize(ast.UnsignedIntTy))
      return GetType(ast.UnsignedIntTy);

    if (bit_size == ast.getTypeSize(ast.UnsignedLongTy))
      return GetType(ast.UnsignedLongTy);

    if (bit_size == ast.getTypeSize(ast.UnsignedLongLongTy))
      return GetType(ast.UnsignedLongLongTy);

    if (bit_size == ast.getTypeSize(ast.UnsignedInt128Ty))
      return GetType(ast.UnsignedInt128Ty);
  }
  return CompilerType();
}

CompilerType TypeSystemTsuki::GetPointerSizedIntType(bool is_signed) {
  if (!getASTContext().VoidPtrTy)
    return {};

  return GetIntTypeFromBitSize(
      getASTContext().getTypeSize(getASTContext().VoidPtrTy), is_signed);
}

CompilerType TypeSystemTsuki::GetPointerDiffType(bool is_signed) {
  // Check if builtin types are initialized.
  if (!getASTContext().VoidPtrTy)
    return {};

  if (is_signed)
    return GetType(getASTContext().getPointerDiffType());
  return GetType(getASTContext().getUnsignedPointerDiffType());
}

void TypeSystemTsuki::DumpDeclContextHiearchy(tsuki::DeclContext *decl_ctx) {
  if (decl_ctx) {
    DumpDeclContextHiearchy(decl_ctx->getParent());

    tsuki::NamedDecl *named_decl = llvm::dyn_cast<tsuki::NamedDecl>(decl_ctx);
    if (named_decl) {
      printf("%20s: %s\n", decl_ctx->getDeclKindName(),
             named_decl->getDeclName().getAsString().c_str());
    } else {
      printf("%20s\n", decl_ctx->getDeclKindName());
    }
  }
}

void TypeSystemTsuki::DumpDeclHiearchy(tsuki::Decl *decl) {
  if (decl == nullptr)
    return;
  DumpDeclContextHiearchy(decl->getDeclContext());

  tsuki::RecordDecl *record_decl = llvm::dyn_cast<tsuki::RecordDecl>(decl);
  if (record_decl) {
    bool is_injected_class_name =
        llvm::isa<tsuki::CXXRecordDecl>(record_decl) &&
        llvm::cast<CXXRecordDecl>(record_decl)->isInjectedClassName();
    printf("%20s: %s%s\n", decl->getDeclKindName(),
           record_decl->getDeclName().getAsString().c_str(),
           is_injected_class_name ? " (injected class name)" : "");

  } else {
    tsuki::NamedDecl *named_decl = llvm::dyn_cast<tsuki::NamedDecl>(decl);
    if (named_decl) {
      printf("%20s: %s\n", decl->getDeclKindName(),
             named_decl->getDeclName().getAsString().c_str());
    } else {
      printf("%20s\n", decl->getDeclKindName());
    }
  }
}

bool TypeSystemTsuki::GetCompleteDecl(tsuki::ASTContext *ast,
                                      tsuki::Decl *decl) {
  if (!decl)
    return false;

  ExternalASTSource *ast_source = ast->getExternalSource();

  if (!ast_source)
    return false;

  if (tsuki::TagDecl *tag_decl = llvm::dyn_cast<tsuki::TagDecl>(decl)) {
    if (tag_decl->isCompleteDefinition())
      return true;

    if (!tag_decl->hasExternalLexicalStorage())
      return false;

    ast_source->CompleteType(tag_decl);

    return !ast->getCanonicalTagType(tag_decl)->isIncompleteType();
  } else if (tsuki::ObjCInterfaceDecl *objc_interface_decl =
                 llvm::dyn_cast<tsuki::ObjCInterfaceDecl>(decl)) {
    if (objc_interface_decl->getDefinition())
      return true;

    if (!objc_interface_decl->hasExternalLexicalStorage())
      return false;

    ast_source->CompleteType(objc_interface_decl);

    return !objc_interface_decl->getTypeForDecl()->isIncompleteType();
  } else {
    return false;
  }
}

void TypeSystemTsuki::SetMetadataAsUserID(const tsuki::Decl *decl,
                                          user_id_t user_id) {
  TsukiASTMetadata meta_data;
  meta_data.SetUserID(user_id);
  SetMetadata(decl, meta_data);
}

void TypeSystemTsuki::SetMetadataAsUserID(const tsuki::Type *type,
                                          user_id_t user_id) {
  TsukiASTMetadata meta_data;
  meta_data.SetUserID(user_id);
  SetMetadata(type, meta_data);
}

void TypeSystemTsuki::SetMetadata(const tsuki::Decl *object,
                                  TsukiASTMetadata metadata) {
  m_decl_metadata[object] = metadata;
}

void TypeSystemTsuki::SetMetadata(const tsuki::Type *object,
                                  TsukiASTMetadata metadata) {
  m_type_metadata[object] = metadata;
}

std::optional<TsukiASTMetadata>
TypeSystemTsuki::GetMetadata(const tsuki::Decl *object) {
  auto It = m_decl_metadata.find(object);
  if (It != m_decl_metadata.end())
    return It->second;

  return std::nullopt;
}

std::optional<TsukiASTMetadata>
TypeSystemTsuki::GetMetadata(const tsuki::Type *object) {
  auto It = m_type_metadata.find(object);
  if (It != m_type_metadata.end())
    return It->second;

  return std::nullopt;
}

tsuki::DeclContext *
TypeSystemTsuki::GetDeclContextForType(const CompilerType &type) {
  return GetDeclContextForType(TsukiUtil::GetQualType(type));
}

CompilerDeclContext
TypeSystemTsuki::GetCompilerDeclContextForType(const CompilerType &type) {
  if (auto *decl_context = GetDeclContextForType(type))
    return CreateDeclContext(decl_context);
  return CompilerDeclContext();
}

/// Aggressively desugar the provided type, skipping past various kinds of
/// syntactic sugar and other constructs one typically wants to ignore.
/// The \p mask argument allows one to skip certain kinds of simplifications,
/// when one wishes to handle a certain kind of type directly.
static QualType
RemoveWrappingTypes(QualType type, ArrayRef<tsuki::Type::TypeClass> mask = {}) {
  while (true) {
    if (find(mask, type->getTypeClass()) != mask.end())
      return type;
    switch (type->getTypeClass()) {
    // This is not fully correct as _Atomic is more than sugar, but it is
    // sufficient for the purposes we care about.
    case tsuki::Type::Atomic:
      type = cast<tsuki::AtomicType>(type)->getValueType();
      break;
    case tsuki::Type::Auto:
    case tsuki::Type::Decltype:
    case tsuki::Type::Paren:
    case tsuki::Type::SubstTemplateTypeParm:
    case tsuki::Type::TemplateSpecialization:
    case tsuki::Type::Typedef:
    case tsuki::Type::TypeOf:
    case tsuki::Type::TypeOfExpr:
    case tsuki::Type::Using:
    case tsuki::Type::PredefinedSugar:
      type = type->getLocallyUnqualifiedSingleStepDesugaredType();
      break;
    default:
      return type;
    }
  }
}

tsuki::DeclContext *
TypeSystemTsuki::GetDeclContextForType(tsuki::QualType type) {
  if (type.isNull())
    return nullptr;

  tsuki::QualType qual_type = RemoveWrappingTypes(type.getCanonicalType());
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::ObjCInterface:
    return llvm::cast<tsuki::ObjCObjectType>(qual_type.getTypePtr())
        ->getInterface();
  case tsuki::Type::ObjCObjectPointer:
    return GetDeclContextForType(
        llvm::cast<tsuki::ObjCObjectPointerType>(qual_type.getTypePtr())
            ->getPointeeType());
  case tsuki::Type::Enum:
  case tsuki::Type::Record:
    return llvm::cast<tsuki::TagType>(qual_type)
        ->getDecl()
        ->getDefinitionOrSelf();
  default:
    break;
  }
  // No DeclContext in this type...
  return nullptr;
}

/// Returns the tsuki::RecordType of the specified \ref qual_type. This
/// function will try to complete the type if necessary (and allowed
/// by the specified \ref allow_completion). If we fail to return a *complete*
/// type, returns nullptr.
static const tsuki::RecordType *
GetCompleteRecordType(const tsuki::ASTContext *ast, tsuki::QualType qual_type) {
  assert(qual_type->isRecordType());

  const auto *tag_type = llvm::cast<tsuki::RecordType>(qual_type.getTypePtr());

  tsuki::CXXRecordDecl *cxx_record_decl = qual_type->getAsCXXRecordDecl();

  // RecordType with no way of completing it, return the plain
  // TagType.
  if (!cxx_record_decl || !cxx_record_decl->hasExternalLexicalStorage())
    return tag_type;

  const bool is_complete = cxx_record_decl->isCompleteDefinition();
  const bool fields_loaded =
      cxx_record_decl->hasLoadedFieldsFromExternalStorage();

  // Already completed this type, nothing to be done.
  if (is_complete && fields_loaded)
    return tag_type;

  // Call the field_begin() accessor to for it to use the external source
  // to load the fields...
  //
  // TODO: if we need to complete the type but have no external source,
  // shouldn't we error out instead?
  tsuki::ExternalASTSource *external_ast_source = ast->getExternalSource();
  if (external_ast_source) {
    external_ast_source->CompleteType(cxx_record_decl);
    if (cxx_record_decl->isCompleteDefinition()) {
      cxx_record_decl->field_begin();
      cxx_record_decl->setHasLoadedFieldsFromExternalStorage(true);
    }
  }

  return tag_type;
}

/// Returns the tsuki::EnumType of the specified \ref qual_type. This
/// function will try to complete the type if necessary (and allowed
/// by the specified \ref allow_completion). If we fail to return a *complete*
/// type, returns nullptr.
static const tsuki::EnumType *GetCompleteEnumType(const tsuki::ASTContext *ast,
                                                  tsuki::QualType qual_type) {
  assert(qual_type->isEnumeralType());
  assert(ast);

  const tsuki::EnumType *enum_type =
      llvm::cast<tsuki::EnumType>(qual_type.getTypePtr());

  auto *tag_decl = enum_type->getAsTagDecl();
  assert(tag_decl);

  // Already completed, nothing to be done.
  if (tag_decl->getDefinition())
    return enum_type;

  // No definition but can't complete it, error out.
  if (!tag_decl->hasExternalLexicalStorage())
    return nullptr;

  // We can't complete the type without an external source.
  tsuki::ExternalASTSource *external_ast_source = ast->getExternalSource();
  if (!external_ast_source)
    return nullptr;

  external_ast_source->CompleteType(tag_decl);
  return enum_type;
}

/// Returns the tsuki::ObjCObjectType of the specified \ref qual_type. This
/// function will try to complete the type if necessary (and allowed
/// by the specified \ref allow_completion). If we fail to return a *complete*
/// type, returns nullptr.
static const tsuki::ObjCObjectType *
GetCompleteObjCObjectType(const tsuki::ASTContext *ast, QualType qual_type) {
  assert(qual_type->isObjCObjectType());
  assert(ast);

  const tsuki::ObjCObjectType *objc_class_type =
      llvm::cast<tsuki::ObjCObjectType>(qual_type);

  tsuki::ObjCInterfaceDecl *class_interface_decl =
      objc_class_type->getInterface();
  // We currently can't complete objective C types through the newly added
  // ASTContext because it only supports TagDecl objects right now...
  if (!class_interface_decl)
    return objc_class_type;

  // Already complete, nothing to be done.
  if (class_interface_decl->getDefinition())
    return objc_class_type;

  // No definition but can't complete it, error out.
  if (!class_interface_decl->hasExternalLexicalStorage())
    return nullptr;

  // We can't complete the type without an external source.
  tsuki::ExternalASTSource *external_ast_source = ast->getExternalSource();
  if (!external_ast_source)
    return nullptr;

  external_ast_source->CompleteType(class_interface_decl);
  return objc_class_type;
}

static bool GetCompleteQualType(const tsuki::ASTContext *ast,
                                tsuki::QualType qual_type) {
  qual_type = RemoveWrappingTypes(qual_type);
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::ConstantArray:
  case tsuki::Type::IncompleteArray:
  case tsuki::Type::VariableArray: {
    const tsuki::ArrayType *array_type =
        llvm::dyn_cast<tsuki::ArrayType>(qual_type.getTypePtr());

    if (array_type)
      return GetCompleteQualType(ast, array_type->getElementType());
  } break;
  case tsuki::Type::Record: {
    if (const auto *RT = GetCompleteRecordType(ast, qual_type))
      return !RT->isIncompleteType();

    return false;
  } break;

  case tsuki::Type::Enum: {
    if (const auto *ET = GetCompleteEnumType(ast, qual_type))
      return !ET->isIncompleteType();

    return false;
  } break;
  case tsuki::Type::ObjCObject:
  case tsuki::Type::ObjCInterface: {
    if (const auto *OT = GetCompleteObjCObjectType(ast, qual_type))
      return !OT->isIncompleteType();

    return false;
  } break;

  case tsuki::Type::Attributed:
    return GetCompleteQualType(
        ast, llvm::cast<tsuki::AttributedType>(qual_type)->getModifiedType());

  case tsuki::Type::MemberPointer:
    // MS C++ ABI requires type of the class to be complete of which the pointee
    // is a member.
    if (ast->getTargetInfo().getCXXABI().isMicrosoft()) {
      auto *MPT = qual_type.getTypePtr()->castAs<tsuki::MemberPointerType>();
      if (auto *RD = MPT->getMostRecentCXXRecordDecl())
        GetCompleteRecordType(ast, ast->getCanonicalTagType(RD));

      return !qual_type.getTypePtr()->isIncompleteType();
    }
    break;

  default:
    break;
  }

  return true;
}

// Tests

#ifndef NDEBUG
bool TypeSystemTsuki::Verify(lldb::opaque_compiler_type_t type) {
  return !type || llvm::isa<tsuki::Type>(GetQualType(type).getTypePtr());
}
#endif

bool TypeSystemTsuki::IsAggregateType(lldb::opaque_compiler_type_t type) {
  tsuki::QualType qual_type(RemoveWrappingTypes(GetCanonicalQualType(type)));

  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::IncompleteArray:
  case tsuki::Type::VariableArray:
  case tsuki::Type::ConstantArray:
  case tsuki::Type::ExtVector:
  case tsuki::Type::Vector:
  case tsuki::Type::Record:
  case tsuki::Type::ObjCObject:
  case tsuki::Type::ObjCInterface:
    return true;
  default:
    break;
  }
  // The tsuki type does have a value
  return false;
}

bool TypeSystemTsuki::IsAnonymousType(lldb::opaque_compiler_type_t type) {
  tsuki::QualType qual_type(RemoveWrappingTypes(GetCanonicalQualType(type)));

  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Record: {
    if (const tsuki::RecordType *record_type =
            llvm::dyn_cast_or_null<tsuki::RecordType>(
                qual_type.getTypePtrOrNull())) {
      if (const tsuki::RecordDecl *record_decl = record_type->getDecl()) {
        return record_decl->isAnonymousStructOrUnion();
      }
    }
    break;
  }
  default:
    break;
  }
  // The tsuki type does have a value
  return false;
}

bool TypeSystemTsuki::IsArrayType(lldb::opaque_compiler_type_t type,
                                  CompilerType *element_type_ptr,
                                  uint64_t *size, bool *is_incomplete) {
  tsuki::QualType qual_type(RemoveWrappingTypes(GetCanonicalQualType(type)));

  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  default:
    break;

  case tsuki::Type::ConstantArray:
    if (element_type_ptr)
      element_type_ptr->SetCompilerType(
          weak_from_this(), llvm::cast<tsuki::ConstantArrayType>(qual_type)
                                ->getElementType()
                                .getAsOpaquePtr());
    if (size)
      *size = llvm::cast<tsuki::ConstantArrayType>(qual_type)
                  ->getSize()
                  .getLimitedValue(ULLONG_MAX);
    if (is_incomplete)
      *is_incomplete = false;
    return true;

  case tsuki::Type::IncompleteArray:
    if (element_type_ptr)
      element_type_ptr->SetCompilerType(
          weak_from_this(), llvm::cast<tsuki::IncompleteArrayType>(qual_type)
                                ->getElementType()
                                .getAsOpaquePtr());
    if (size)
      *size = 0;
    if (is_incomplete)
      *is_incomplete = true;
    return true;

  case tsuki::Type::VariableArray:
    if (element_type_ptr)
      element_type_ptr->SetCompilerType(
          weak_from_this(), llvm::cast<tsuki::VariableArrayType>(qual_type)
                                ->getElementType()
                                .getAsOpaquePtr());
    if (size)
      *size = 0;
    if (is_incomplete)
      *is_incomplete = false;
    return true;

  case tsuki::Type::DependentSizedArray:
    if (element_type_ptr)
      element_type_ptr->SetCompilerType(
          weak_from_this(),
          llvm::cast<tsuki::DependentSizedArrayType>(qual_type)
              ->getElementType()
              .getAsOpaquePtr());
    if (size)
      *size = 0;
    if (is_incomplete)
      *is_incomplete = false;
    return true;
  }
  if (element_type_ptr)
    element_type_ptr->Clear();
  if (size)
    *size = 0;
  if (is_incomplete)
    *is_incomplete = false;
  return false;
}

bool TypeSystemTsuki::IsVectorType(lldb::opaque_compiler_type_t type,
                                   CompilerType *element_type, uint64_t *size) {
  tsuki::QualType qual_type(GetCanonicalQualType(type));

  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Vector: {
    const tsuki::VectorType *vector_type =
        qual_type->getAs<tsuki::VectorType>();
    if (vector_type) {
      if (size)
        *size = vector_type->getNumElements();
      if (element_type)
        *element_type = GetType(vector_type->getElementType());
    }
    return true;
  } break;
  case tsuki::Type::ExtVector: {
    const tsuki::ExtVectorType *ext_vector_type =
        qual_type->getAs<tsuki::ExtVectorType>();
    if (ext_vector_type) {
      if (size)
        *size = ext_vector_type->getNumElements();
      if (element_type)
        *element_type =
            CompilerType(weak_from_this(),
                         ext_vector_type->getElementType().getAsOpaquePtr());
    }
    return true;
  }
  default:
    break;
  }
  return false;
}

bool TypeSystemTsuki::IsRuntimeGeneratedType(
    lldb::opaque_compiler_type_t type) {
  tsuki::DeclContext *decl_ctx = GetDeclContextForType(GetQualType(type));
  if (!decl_ctx)
    return false;

  if (!llvm::isa<tsuki::ObjCInterfaceDecl>(decl_ctx))
    return false;

  tsuki::ObjCInterfaceDecl *result_iface_decl =
      llvm::dyn_cast<tsuki::ObjCInterfaceDecl>(decl_ctx);

  std::optional<TsukiASTMetadata> ast_metadata = GetMetadata(result_iface_decl);
  if (!ast_metadata)
    return false;

  return (ast_metadata->GetISAPtr() != 0);
}

bool TypeSystemTsuki::IsCharType(lldb::opaque_compiler_type_t type) {
  return GetQualType(type).getUnqualifiedType()->isCharType();
}

bool TypeSystemTsuki::IsCompleteType(lldb::opaque_compiler_type_t type) {
  // If the type hasn't been lazily completed yet, complete it now so that we
  // can give the caller an accurate answer whether the type actually has a
  // definition. Without completing the type now we would just tell the user
  // the current (internal) completeness state of the type and most users don't
  // care (or even know) about this behavior.
  return GetCompleteQualType(&getASTContext(), GetQualType(type));
}

bool TypeSystemTsuki::IsConst(lldb::opaque_compiler_type_t type) {
  return GetQualType(type).isConstQualified();
}

bool TypeSystemTsuki::IsCStringType(lldb::opaque_compiler_type_t type,
                                    uint32_t &length) {
  CompilerType pointee_or_element_tsuki_type;
  length = 0;
  Flags type_flags(GetTypeInfo(type, &pointee_or_element_tsuki_type));

  if (!pointee_or_element_tsuki_type.IsValid())
    return false;

  if (type_flags.AnySet(eTypeIsArray | eTypeIsPointer)) {
    if (pointee_or_element_tsuki_type.IsCharType()) {
      if (type_flags.Test(eTypeIsArray)) {
        // We know the size of the array and it could be a C string since it is
        // an array of characters
        length = llvm::cast<tsuki::ConstantArrayType>(
                     GetCanonicalQualType(type).getTypePtr())
                     ->getSize()
                     .getLimitedValue();
      }
      return true;
    }
  }
  return false;
}

unsigned TypeSystemTsuki::GetPtrAuthKey(lldb::opaque_compiler_type_t type) {
  if (type) {
    tsuki::QualType qual_type(GetCanonicalQualType(type));
    if (auto pointer_auth = qual_type.getPointerAuth())
      return pointer_auth.getKey();
  }
  return 0;
}

unsigned
TypeSystemTsuki::GetPtrAuthDiscriminator(lldb::opaque_compiler_type_t type) {
  if (type) {
    tsuki::QualType qual_type(GetCanonicalQualType(type));
    if (auto pointer_auth = qual_type.getPointerAuth())
      return pointer_auth.getExtraDiscriminator();
  }
  return 0;
}

bool TypeSystemTsuki::GetPtrAuthAddressDiversity(
    lldb::opaque_compiler_type_t type) {
  if (type) {
    tsuki::QualType qual_type(GetCanonicalQualType(type));
    if (auto pointer_auth = qual_type.getPointerAuth())
      return pointer_auth.isAddressDiscriminated();
  }
  return false;
}

bool TypeSystemTsuki::IsFunctionType(lldb::opaque_compiler_type_t type) {
  auto isFunctionType = [&](tsuki::QualType qual_type) {
    return qual_type->isFunctionType();
  };

  return IsTypeImpl(type, isFunctionType);
}

// Used to detect "Homogeneous Floating-point Aggregates"
uint32_t
TypeSystemTsuki::IsHomogeneousAggregate(lldb::opaque_compiler_type_t type,
                                        CompilerType *base_type_ptr) {
  if (!type)
    return 0;

  tsuki::QualType qual_type(RemoveWrappingTypes(GetCanonicalQualType(type)));
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Record:
    if (GetCompleteType(type)) {
      const tsuki::CXXRecordDecl *cxx_record_decl =
          qual_type->getAsCXXRecordDecl();
      if (cxx_record_decl) {
        if (cxx_record_decl->getNumBases() || cxx_record_decl->isDynamicClass())
          return 0;
      }
      const tsuki::RecordType *record_type =
          llvm::cast<tsuki::RecordType>(qual_type.getTypePtr());
      if (record_type) {
        if (const tsuki::RecordDecl *record_decl =
                record_type->getDecl()->getDefinition()) {
          // We are looking for a structure that contains only floating point
          // types
          tsuki::RecordDecl::field_iterator field_pos,
              field_end = record_decl->field_end();
          uint32_t num_fields = 0;
          bool is_hva = false;
          bool is_hfa = false;
          tsuki::QualType base_qual_type;
          uint64_t base_bitwidth = 0;
          for (field_pos = record_decl->field_begin(); field_pos != field_end;
               ++field_pos) {
            tsuki::QualType field_qual_type = field_pos->getType();
            uint64_t field_bitwidth = getASTContext().getTypeSize(qual_type);
            if (field_qual_type->isFloatingType()) {
              if (field_qual_type->isComplexType())
                return 0;
              else {
                if (num_fields == 0)
                  base_qual_type = field_qual_type;
                else {
                  if (is_hva)
                    return 0;
                  is_hfa = true;
                  if (field_qual_type.getTypePtr() !=
                      base_qual_type.getTypePtr())
                    return 0;
                }
              }
            } else if (field_qual_type->isVectorType() ||
                       field_qual_type->isExtVectorType()) {
              if (num_fields == 0) {
                base_qual_type = field_qual_type;
                base_bitwidth = field_bitwidth;
              } else {
                if (is_hfa)
                  return 0;
                is_hva = true;
                if (base_bitwidth != field_bitwidth)
                  return 0;
                if (field_qual_type.getTypePtr() != base_qual_type.getTypePtr())
                  return 0;
              }
            } else
              return 0;
            ++num_fields;
          }
          if (base_type_ptr)
            *base_type_ptr =
                CompilerType(weak_from_this(), base_qual_type.getAsOpaquePtr());
          return num_fields;
        }
      }
    }
    break;

  default:
    break;
  }
  return 0;
}

size_t TypeSystemTsuki::GetNumberOfFunctionArguments(
    lldb::opaque_compiler_type_t type) {
  if (type) {
    tsuki::QualType qual_type(GetCanonicalQualType(type));
    const tsuki::FunctionProtoType *func =
        llvm::dyn_cast<tsuki::FunctionProtoType>(qual_type.getTypePtr());
    if (func)
      return func->getNumParams();
  }
  return 0;
}

CompilerType
TypeSystemTsuki::GetFunctionArgumentAtIndex(lldb::opaque_compiler_type_t type,
                                            const size_t index) {
  if (type) {
    tsuki::QualType qual_type(GetQualType(type));
    const tsuki::FunctionProtoType *func =
        llvm::dyn_cast<tsuki::FunctionProtoType>(qual_type.getTypePtr());
    if (func) {
      if (index < func->getNumParams())
        return CompilerType(weak_from_this(), func->getParamType(index).getAsOpaquePtr());
    }
  }
  return CompilerType();
}

bool TypeSystemTsuki::IsTypeImpl(
    lldb::opaque_compiler_type_t type,
    llvm::function_ref<bool(tsuki::QualType)> predicate) const {
  if (type) {
    tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));

    if (predicate(qual_type))
      return true;

    const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
    switch (type_class) {
    default:
      break;

    case tsuki::Type::LValueReference:
    case tsuki::Type::RValueReference: {
      const tsuki::ReferenceType *reference_type =
          llvm::cast<tsuki::ReferenceType>(qual_type.getTypePtr());
      if (reference_type)
        return IsTypeImpl(reference_type->getPointeeType().getAsOpaquePtr(), predicate);
    } break;
    }
  }
  return false;
}

bool TypeSystemTsuki::IsMemberFunctionPointerType(
    lldb::opaque_compiler_type_t type) {
  auto isMemberFunctionPointerType = [](tsuki::QualType qual_type) {
    return qual_type->isMemberFunctionPointerType();
  };

  return IsTypeImpl(type, isMemberFunctionPointerType);
}

bool TypeSystemTsuki::IsMemberDataPointerType(
    lldb::opaque_compiler_type_t type) {
  auto isMemberDataPointerType = [](tsuki::QualType qual_type) {
    return qual_type->isMemberDataPointerType();
  };

  return IsTypeImpl(type, isMemberDataPointerType);
}

bool TypeSystemTsuki::IsFunctionPointerType(lldb::opaque_compiler_type_t type) {
  auto isFunctionPointerType = [](tsuki::QualType qual_type) {
    return qual_type->isFunctionPointerType();
  };

  return IsTypeImpl(type, isFunctionPointerType);
}

bool TypeSystemTsuki::IsBlockPointerType(
    lldb::opaque_compiler_type_t type,
    CompilerType *function_pointer_type_ptr) {
  auto isBlockPointerType = [&](tsuki::QualType qual_type) {
    if (qual_type->isBlockPointerType()) {
      if (function_pointer_type_ptr) {
        const tsuki::BlockPointerType *block_pointer_type =
            qual_type->castAs<tsuki::BlockPointerType>();
        QualType pointee_type = block_pointer_type->getPointeeType();
        QualType function_pointer_type = m_ast_up->getPointerType(pointee_type);
        *function_pointer_type_ptr = CompilerType(
            weak_from_this(), function_pointer_type.getAsOpaquePtr());
      }
      return true;
    }

    return false;
  };

  return IsTypeImpl(type, isBlockPointerType);
}

bool TypeSystemTsuki::IsIntegerType(lldb::opaque_compiler_type_t type,
                                    bool &is_signed) {
  if (!type)
    return false;

  tsuki::QualType qual_type(GetCanonicalQualType(type));
  if (qual_type.isNull())
    return false;

  // Note, using 'isIntegralType' as opposed to 'isIntegerType' because
  // the latter treats unscoped enums as integer types (which is not true
  // in C++). The former accounts for this.
  if (!qual_type->isIntegralType(getASTContext()))
    return false;

  is_signed = qual_type->isSignedIntegerType();

  return true;
}

bool TypeSystemTsuki::IsEnumerationType(lldb::opaque_compiler_type_t type,
                                        bool &is_signed) {
  if (type) {
    const tsuki::EnumType *enum_type = llvm::dyn_cast<tsuki::EnumType>(
        GetCanonicalQualType(type)->getCanonicalTypeInternal());

    if (enum_type) {
      is_signed = enum_type->isSignedIntegerOrEnumerationType();
      return true;
    }
  }

  return false;
}

bool TypeSystemTsuki::IsScopedEnumerationType(
    lldb::opaque_compiler_type_t type) {
  if (type) {
    const tsuki::EnumType *enum_type = llvm::dyn_cast<tsuki::EnumType>(
        GetCanonicalQualType(type)->getCanonicalTypeInternal());

    if (enum_type) {
      return enum_type->isScopedEnumeralType();
    }
  }

  return false;
}

bool TypeSystemTsuki::IsPointerType(lldb::opaque_compiler_type_t type,
                                    CompilerType *pointee_type) {
  if (type) {
    tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));
    const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
    switch (type_class) {
    case tsuki::Type::Builtin:
      switch (llvm::cast<tsuki::BuiltinType>(qual_type)->getKind()) {
      default:
        break;
      case tsuki::BuiltinType::ObjCId:
      case tsuki::BuiltinType::ObjCClass:
        return true;
      }
      return false;
    case tsuki::Type::ObjCObjectPointer:
      if (pointee_type)
        pointee_type->SetCompilerType(
            weak_from_this(),
            llvm::cast<tsuki::ObjCObjectPointerType>(qual_type)
                ->getPointeeType()
                .getAsOpaquePtr());
      return true;
    case tsuki::Type::BlockPointer:
      if (pointee_type)
        pointee_type->SetCompilerType(
            weak_from_this(), llvm::cast<tsuki::BlockPointerType>(qual_type)
                                  ->getPointeeType()
                                  .getAsOpaquePtr());
      return true;
    case tsuki::Type::Pointer:
      if (pointee_type)
        pointee_type->SetCompilerType(weak_from_this(),
                                      llvm::cast<tsuki::PointerType>(qual_type)
                                          ->getPointeeType()
                                          .getAsOpaquePtr());
      return true;
    case tsuki::Type::MemberPointer:
      if (pointee_type)
        pointee_type->SetCompilerType(
            weak_from_this(), llvm::cast<tsuki::MemberPointerType>(qual_type)
                                  ->getPointeeType()
                                  .getAsOpaquePtr());
      return true;
    default:
      break;
    }
  }
  if (pointee_type)
    pointee_type->Clear();
  return false;
}

bool TypeSystemTsuki::IsPointerOrReferenceType(
    lldb::opaque_compiler_type_t type, CompilerType *pointee_type) {
  if (type) {
    tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));
    const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
    switch (type_class) {
    case tsuki::Type::Builtin:
      switch (llvm::cast<tsuki::BuiltinType>(qual_type)->getKind()) {
      default:
        break;
      case tsuki::BuiltinType::ObjCId:
      case tsuki::BuiltinType::ObjCClass:
        return true;
      }
      return false;
    case tsuki::Type::ObjCObjectPointer:
      if (pointee_type)
        pointee_type->SetCompilerType(
            weak_from_this(),
            llvm::cast<tsuki::ObjCObjectPointerType>(qual_type)
                ->getPointeeType()
                .getAsOpaquePtr());
      return true;
    case tsuki::Type::BlockPointer:
      if (pointee_type)
        pointee_type->SetCompilerType(
            weak_from_this(), llvm::cast<tsuki::BlockPointerType>(qual_type)
                                  ->getPointeeType()
                                  .getAsOpaquePtr());
      return true;
    case tsuki::Type::Pointer:
      if (pointee_type)
        pointee_type->SetCompilerType(weak_from_this(),
                                      llvm::cast<tsuki::PointerType>(qual_type)
                                          ->getPointeeType()
                                          .getAsOpaquePtr());
      return true;
    case tsuki::Type::MemberPointer:
      if (pointee_type)
        pointee_type->SetCompilerType(
            weak_from_this(), llvm::cast<tsuki::MemberPointerType>(qual_type)
                                  ->getPointeeType()
                                  .getAsOpaquePtr());
      return true;
    case tsuki::Type::LValueReference:
      if (pointee_type)
        pointee_type->SetCompilerType(
            weak_from_this(), llvm::cast<tsuki::LValueReferenceType>(qual_type)
                                  ->desugar()
                                  .getAsOpaquePtr());
      return true;
    case tsuki::Type::RValueReference:
      if (pointee_type)
        pointee_type->SetCompilerType(
            weak_from_this(), llvm::cast<tsuki::RValueReferenceType>(qual_type)
                                  ->desugar()
                                  .getAsOpaquePtr());
      return true;
    default:
      break;
    }
  }
  if (pointee_type)
    pointee_type->Clear();
  return false;
}

bool TypeSystemTsuki::IsReferenceType(lldb::opaque_compiler_type_t type,
                                      CompilerType *pointee_type,
                                      bool *is_rvalue) {
  if (type) {
    tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));
    const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();

    switch (type_class) {
    case tsuki::Type::LValueReference:
      if (pointee_type)
        pointee_type->SetCompilerType(
            weak_from_this(), llvm::cast<tsuki::LValueReferenceType>(qual_type)
                                  ->desugar()
                                  .getAsOpaquePtr());
      if (is_rvalue)
        *is_rvalue = false;
      return true;
    case tsuki::Type::RValueReference:
      if (pointee_type)
        pointee_type->SetCompilerType(
            weak_from_this(), llvm::cast<tsuki::RValueReferenceType>(qual_type)
                                  ->desugar()
                                  .getAsOpaquePtr());
      if (is_rvalue)
        *is_rvalue = true;
      return true;

    default:
      break;
    }
  }
  if (pointee_type)
    pointee_type->Clear();
  return false;
}

bool TypeSystemTsuki::IsFloatingPointType(lldb::opaque_compiler_type_t type) {
  if (!type)
    return false;

  tsuki::QualType qual_type(GetCanonicalQualType(type));
  if (qual_type.isNull())
    return false;

  return qual_type->isFloatingType();
}

bool TypeSystemTsuki::IsDefined(lldb::opaque_compiler_type_t type) {
  if (!type)
    return false;

  tsuki::QualType qual_type(GetQualType(type));
  const tsuki::TagType *tag_type =
      llvm::dyn_cast<tsuki::TagType>(qual_type.getTypePtr());
  if (tag_type) {
    if (tsuki::TagDecl *tag_decl = tag_type->getDecl()->getDefinition())
      return tag_decl->isCompleteDefinition();
    return false;
  } else {
    const tsuki::ObjCObjectType *objc_class_type =
        llvm::dyn_cast<tsuki::ObjCObjectType>(qual_type);
    if (objc_class_type) {
      tsuki::ObjCInterfaceDecl *class_interface_decl =
          objc_class_type->getInterface();
      if (class_interface_decl)
        return class_interface_decl->getDefinition() != nullptr;
      return false;
    }
  }
  return true;
}

bool TypeSystemTsuki::IsObjCClassType(const CompilerType &type) {
  if (TsukiUtil::IsTsukiType(type)) {
    tsuki::QualType qual_type(TsukiUtil::GetCanonicalQualType(type));

    const tsuki::ObjCObjectPointerType *obj_pointer_type =
        llvm::dyn_cast<tsuki::ObjCObjectPointerType>(qual_type);

    if (obj_pointer_type)
      return obj_pointer_type->isObjCClassType();
  }
  return false;
}

bool TypeSystemTsuki::IsObjCObjectOrInterfaceType(const CompilerType &type) {
  if (TsukiUtil::IsTsukiType(type))
    return TsukiUtil::GetCanonicalQualType(type)->isObjCObjectOrInterfaceType();
  return false;
}

bool TypeSystemTsuki::IsClassType(lldb::opaque_compiler_type_t type) {
  if (!type)
    return false;
  tsuki::QualType qual_type(GetCanonicalQualType(type));
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  return (type_class == tsuki::Type::Record);
}

bool TypeSystemTsuki::IsEnumType(lldb::opaque_compiler_type_t type) {
  if (!type)
    return false;
  tsuki::QualType qual_type(GetCanonicalQualType(type));
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  return (type_class == tsuki::Type::Enum);
}

bool TypeSystemTsuki::IsPolymorphicClass(lldb::opaque_compiler_type_t type) {
  if (type) {
    tsuki::QualType qual_type(GetCanonicalQualType(type));
    const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
    switch (type_class) {
    case tsuki::Type::Record:
      if (GetCompleteType(type)) {
        if (const auto *cxx_record_decl = qual_type->getAsCXXRecordDecl()) {
          // We can't just call is isPolymorphic() here because that just
          // means the current class has virtual functions, it doesn't check
          // if any inherited classes have virtual functions. The doc string
          // in SBType::IsPolymorphicClass() says it is looking for both
          // if the class has virtual methods or if any bases do, so this
          // should be more correct.
          return cxx_record_decl->isDynamicClass();
        }
      }
      break;

    default:
      break;
    }
  }
  return false;
}

bool TypeSystemTsuki::IsPossibleDynamicType(lldb::opaque_compiler_type_t type,
                                            CompilerType *dynamic_pointee_type,
                                            bool check_cplusplus,
                                            bool check_objc) {
  if (dynamic_pointee_type)
    dynamic_pointee_type->Clear();
  if (!type)
    return false;

  auto set_dynamic_pointee_type = [&](tsuki::QualType type) {
    if (dynamic_pointee_type)
      dynamic_pointee_type->SetCompilerType(weak_from_this(),
                                            type.getAsOpaquePtr());
  };

  tsuki::QualType pointee_qual_type;
  tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));
  switch (qual_type->getTypeClass()) {
  case tsuki::Type::Builtin:
    if (check_objc && llvm::cast<tsuki::BuiltinType>(qual_type)->getKind() ==
                          tsuki::BuiltinType::ObjCId) {
      set_dynamic_pointee_type(qual_type);
      return true;
    }
    return false;

  case tsuki::Type::ObjCObjectPointer:
    if (!check_objc)
      return false;
    if (const auto *objc_pointee_type =
            qual_type->getPointeeType().getTypePtrOrNull()) {
      if (const auto *objc_object_type =
              llvm::dyn_cast_or_null<tsuki::ObjCObjectType>(
                  objc_pointee_type)) {
        if (objc_object_type->isObjCClass())
          return false;
      }
    }
    set_dynamic_pointee_type(
        llvm::cast<tsuki::ObjCObjectPointerType>(qual_type)->getPointeeType());
    return true;

  case tsuki::Type::Pointer:
    pointee_qual_type =
        llvm::cast<tsuki::PointerType>(qual_type)->getPointeeType();
    break;

  case tsuki::Type::LValueReference:
  case tsuki::Type::RValueReference:
    pointee_qual_type =
        llvm::cast<tsuki::ReferenceType>(qual_type)->getPointeeType();
    break;

  default:
    return false;
  }

  // Check to make sure what we are pointing to is a possible dynamic C++ type
  // We currently accept any "void *" (in case we have a class that has been
  // watered down to an opaque pointer) and virtual C++ classes.
  switch (pointee_qual_type.getCanonicalType()->getTypeClass()) {
  case tsuki::Type::Builtin:
    switch (llvm::cast<tsuki::BuiltinType>(pointee_qual_type)->getKind()) {
    case tsuki::BuiltinType::UnknownAny:
    case tsuki::BuiltinType::Void:
      set_dynamic_pointee_type(pointee_qual_type);
      return true;
    default:
      return false;
    }

  case tsuki::Type::Record: {
    if (!check_cplusplus)
      return false;
    tsuki::CXXRecordDecl *cxx_record_decl =
        pointee_qual_type->getAsCXXRecordDecl();
    if (!cxx_record_decl)
      return false;

    bool success;
    if (cxx_record_decl->isCompleteDefinition())
      success = cxx_record_decl->isDynamicClass();
    else {
      std::optional<TsukiASTMetadata> metadata = GetMetadata(cxx_record_decl);
      std::optional<bool> is_dynamic =
          metadata ? metadata->GetIsDynamicCXXType() : std::nullopt;
      if (is_dynamic)
        success = *is_dynamic;
      else if (GetType(pointee_qual_type).GetCompleteType())
        success = cxx_record_decl->isDynamicClass();
      else
        success = false;
    }

    if (success)
      set_dynamic_pointee_type(pointee_qual_type);
    return success;
  }

  case tsuki::Type::ObjCObject:
  case tsuki::Type::ObjCInterface:
    if (check_objc) {
      set_dynamic_pointee_type(pointee_qual_type);
      return true;
    }
    break;

  default:
    break;
  }
  return false;
}

bool TypeSystemTsuki::IsScalarType(lldb::opaque_compiler_type_t type) {
  if (!type)
    return false;

  return (GetTypeInfo(type, nullptr) & eTypeIsScalar) != 0;
}

bool TypeSystemTsuki::IsTypedefType(lldb::opaque_compiler_type_t type) {
  if (!type)
    return false;
  return RemoveWrappingTypes(GetQualType(type), {tsuki::Type::Typedef})
             ->getTypeClass() == tsuki::Type::Typedef;
}

bool TypeSystemTsuki::IsVoidType(lldb::opaque_compiler_type_t type) {
  if (!type)
    return false;
  return GetCanonicalQualType(type)->isVoidType();
}

bool TypeSystemTsuki::HasPointerAuthQualifier(
    lldb::opaque_compiler_type_t type) {
  if (!type)
    return false;
  return GetCanonicalQualType(type).getPointerAuth().isPresent();
}

bool TypeSystemTsuki::CanPassInRegisters(const CompilerType &type) {
  if (auto *record_decl =
      TypeSystemTsuki::GetAsRecordDecl(type)) {
    return record_decl->canPassInRegisters();
  }
  return false;
}

bool TypeSystemTsuki::SupportsLanguage(lldb::LanguageType language) {
  return TypeSystemTsukiSupportsLanguage(language);
}

std::optional<std::string>
TypeSystemTsuki::GetCXXClassName(const CompilerType &type) {
  if (!type)
    return std::nullopt;

  tsuki::QualType qual_type(TsukiUtil::GetCanonicalQualType(type));
  if (qual_type.isNull())
    return std::nullopt;

  tsuki::CXXRecordDecl *cxx_record_decl = qual_type->getAsCXXRecordDecl();
  if (!cxx_record_decl)
    return std::nullopt;

  return std::string(cxx_record_decl->getIdentifier()->getNameStart());
}

bool TypeSystemTsuki::IsCXXClassType(const CompilerType &type) {
  if (!type)
    return false;

  tsuki::QualType qual_type(TsukiUtil::GetCanonicalQualType(type));
  return !qual_type.isNull() && qual_type->getAsCXXRecordDecl() != nullptr;
}

bool TypeSystemTsuki::IsBeingDefined(lldb::opaque_compiler_type_t type) {
  if (!type)
    return false;
  tsuki::QualType qual_type(GetCanonicalQualType(type));
  const tsuki::TagType *tag_type = llvm::dyn_cast<tsuki::TagType>(qual_type);
  if (tag_type)
    return tag_type->getDecl()->isEntityBeingDefined();
  return false;
}

bool TypeSystemTsuki::IsObjCObjectPointerType(const CompilerType &type,
                                              CompilerType *class_type_ptr) {
  if (!TsukiUtil::IsTsukiType(type))
    return false;

  tsuki::QualType qual_type(TsukiUtil::GetCanonicalQualType(type));

  if (!qual_type.isNull() && qual_type->isObjCObjectPointerType()) {
    if (class_type_ptr) {
      if (!qual_type->isObjCClassType() && !qual_type->isObjCIdType()) {
        const tsuki::ObjCObjectPointerType *obj_pointer_type =
            llvm::dyn_cast<tsuki::ObjCObjectPointerType>(qual_type);
        if (obj_pointer_type == nullptr)
          class_type_ptr->Clear();
        else
          class_type_ptr->SetCompilerType(
              type.GetTypeSystem(),
              tsuki::QualType(obj_pointer_type->getInterfaceType(), 0)
                  .getAsOpaquePtr());
      }
    }
    return true;
  }
  if (class_type_ptr)
    class_type_ptr->Clear();
  return false;
}

// Type Completion

bool TypeSystemTsuki::GetCompleteType(lldb::opaque_compiler_type_t type) {
  if (!type)
    return false;
  return GetCompleteQualType(&getASTContext(), GetQualType(type));
}

ConstString TypeSystemTsuki::GetTypeName(lldb::opaque_compiler_type_t type,
                                         bool base_only) {
  if (!type)
    return ConstString();

  tsuki::QualType qual_type(GetQualType(type));

  // Remove certain type sugar from the name. Sugar such as elaborated types
  // or template types which only serve to improve diagnostics shouldn't
  // act as their own types from the user's perspective (e.g., formatter
  // shouldn't format a variable differently depending on how the ser has
  // specified the type. '::Type' and 'Type' should behave the same).
  // Typedefs and atomic derived types are not removed as they are actually
  // useful for identifiying specific types.
  qual_type = RemoveWrappingTypes(qual_type,
                                  {tsuki::Type::Typedef, tsuki::Type::Atomic});

  // For a typedef just return the qualified name.
  if (const auto *typedef_type = qual_type->getAs<tsuki::TypedefType>()) {
    const tsuki::TypedefNameDecl *typedef_decl = typedef_type->getDecl();
    return ConstString(GetTypeNameForDecl(typedef_decl));
  }

  // For consistency, this follows the same code path that tsuki uses to emit
  // debug info. This also handles when we don't want any scopes preceding the
  // name.
  if (auto *named_decl = qual_type->getAsTagDecl())
    return ConstString(GetTypeNameForDecl(named_decl, !base_only));

  return ConstString(qual_type.getAsString(GetTypePrintingPolicy()));
}

ConstString
TypeSystemTsuki::GetDisplayTypeName(lldb::opaque_compiler_type_t type) {
  if (!type)
    return ConstString();

  tsuki::QualType qual_type(GetQualType(type));
  tsuki::PrintingPolicy printing_policy(getASTContext().getPrintingPolicy());
  printing_policy.SuppressTagKeyword = true;
  printing_policy.SuppressScope = false;
  printing_policy.SuppressUnwrittenScope = true;
  printing_policy.SuppressInlineNamespace =
      llvm::to_underlying(PrintingPolicy::SuppressInlineNamespaceMode::All);
  return ConstString(qual_type.getAsString(printing_policy));
}

uint32_t
TypeSystemTsuki::GetTypeInfo(lldb::opaque_compiler_type_t type,
                             CompilerType *pointee_or_element_tsuki_type) {
  if (!type)
    return 0;

  if (pointee_or_element_tsuki_type)
    pointee_or_element_tsuki_type->Clear();

  tsuki::QualType qual_type =
      RemoveWrappingTypes(GetQualType(type), {tsuki::Type::Typedef});

  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Attributed:
    return GetTypeInfo(qual_type->castAs<tsuki::AttributedType>()
                           ->getModifiedType()
                           .getAsOpaquePtr(),
                       pointee_or_element_tsuki_type);
  case tsuki::Type::BitInt: {
    uint32_t type_flags = eTypeIsScalar | eTypeIsInteger | eTypeHasValue;
    if (qual_type->isSignedIntegerType())
      type_flags |= eTypeIsSigned;

    return type_flags;
  }
  case tsuki::Type::Builtin: {
    const tsuki::BuiltinType *builtin_type =
        llvm::cast<tsuki::BuiltinType>(qual_type->getCanonicalTypeInternal());

    uint32_t builtin_type_flags = eTypeIsBuiltIn | eTypeHasValue;
    switch (builtin_type->getKind()) {
    case tsuki::BuiltinType::ObjCId:
    case tsuki::BuiltinType::ObjCClass:
      if (pointee_or_element_tsuki_type)
        pointee_or_element_tsuki_type->SetCompilerType(
            weak_from_this(),
            getASTContext().ObjCBuiltinClassTy.getAsOpaquePtr());
      builtin_type_flags |= eTypeIsPointer | eTypeIsObjC;
      break;

    case tsuki::BuiltinType::ObjCSel:
      if (pointee_or_element_tsuki_type)
        pointee_or_element_tsuki_type->SetCompilerType(
            weak_from_this(), getASTContext().CharTy.getAsOpaquePtr());
      builtin_type_flags |= eTypeIsPointer | eTypeIsObjC;
      break;

    case tsuki::BuiltinType::Bool:
    case tsuki::BuiltinType::Char_U:
    case tsuki::BuiltinType::UChar:
    case tsuki::BuiltinType::WChar_U:
    case tsuki::BuiltinType::Char16:
    case tsuki::BuiltinType::Char32:
    case tsuki::BuiltinType::UShort:
    case tsuki::BuiltinType::UInt:
    case tsuki::BuiltinType::ULong:
    case tsuki::BuiltinType::ULongLong:
    case tsuki::BuiltinType::UInt128:
    case tsuki::BuiltinType::Char_S:
    case tsuki::BuiltinType::SChar:
    case tsuki::BuiltinType::WChar_S:
    case tsuki::BuiltinType::Short:
    case tsuki::BuiltinType::Int:
    case tsuki::BuiltinType::Long:
    case tsuki::BuiltinType::LongLong:
    case tsuki::BuiltinType::Int128:
    case tsuki::BuiltinType::Float:
    case tsuki::BuiltinType::Double:
    case tsuki::BuiltinType::LongDouble:
      builtin_type_flags |= eTypeIsScalar;
      if (builtin_type->isInteger()) {
        builtin_type_flags |= eTypeIsInteger;
        if (builtin_type->isSignedInteger())
          builtin_type_flags |= eTypeIsSigned;
      } else if (builtin_type->isFloatingPoint())
        builtin_type_flags |= eTypeIsFloat;
      break;
    default:
      break;
    }
    return builtin_type_flags;
  }

  case tsuki::Type::BlockPointer:
    if (pointee_or_element_tsuki_type)
      pointee_or_element_tsuki_type->SetCompilerType(
          weak_from_this(), qual_type->getPointeeType().getAsOpaquePtr());
    return eTypeIsPointer | eTypeHasChildren | eTypeIsBlock;

  case tsuki::Type::Complex: {
    uint32_t complex_type_flags =
        eTypeIsBuiltIn | eTypeHasValue | eTypeIsComplex;
    const tsuki::ComplexType *complex_type = llvm::dyn_cast<tsuki::ComplexType>(
        qual_type->getCanonicalTypeInternal());
    if (complex_type) {
      tsuki::QualType complex_element_type(complex_type->getElementType());
      if (complex_element_type->isIntegerType())
        complex_type_flags |= eTypeIsInteger;
      else if (complex_element_type->isFloatingType())
        complex_type_flags |= eTypeIsFloat;
    }
    return complex_type_flags;
  } break;

  case tsuki::Type::ConstantArray:
  case tsuki::Type::DependentSizedArray:
  case tsuki::Type::IncompleteArray:
  case tsuki::Type::VariableArray:
    if (pointee_or_element_tsuki_type)
      pointee_or_element_tsuki_type->SetCompilerType(
          weak_from_this(), llvm::cast<tsuki::ArrayType>(qual_type.getTypePtr())
                                ->getElementType()
                                .getAsOpaquePtr());
    return eTypeHasChildren | eTypeIsArray;

  case tsuki::Type::DependentName:
    return 0;
  case tsuki::Type::DependentSizedExtVector:
    return eTypeHasChildren | eTypeIsVector;

  case tsuki::Type::Enum:
    if (pointee_or_element_tsuki_type)
      pointee_or_element_tsuki_type->SetCompilerType(
          weak_from_this(), llvm::cast<tsuki::EnumType>(qual_type)
                                ->getDecl()
                                ->getDefinitionOrSelf()
                                ->getIntegerType()
                                .getAsOpaquePtr());
    return eTypeIsEnumeration | eTypeHasValue;

  case tsuki::Type::FunctionProto:
    return eTypeIsFuncPrototype | eTypeHasValue;
  case tsuki::Type::FunctionNoProto:
    return eTypeIsFuncPrototype | eTypeHasValue;
  case tsuki::Type::InjectedClassName:
    return 0;

  case tsuki::Type::LValueReference:
  case tsuki::Type::RValueReference:
    if (pointee_or_element_tsuki_type)
      pointee_or_element_tsuki_type->SetCompilerType(
          weak_from_this(),
          llvm::cast<tsuki::ReferenceType>(qual_type.getTypePtr())
              ->getPointeeType()
              .getAsOpaquePtr());
    return eTypeHasChildren | eTypeIsReference | eTypeHasValue;

  case tsuki::Type::MemberPointer:
    return eTypeIsPointer | eTypeIsMember | eTypeHasValue;

  case tsuki::Type::ObjCObjectPointer:
    if (pointee_or_element_tsuki_type)
      pointee_or_element_tsuki_type->SetCompilerType(
          weak_from_this(), qual_type->getPointeeType().getAsOpaquePtr());
    return eTypeHasChildren | eTypeIsObjC | eTypeIsClass | eTypeIsPointer |
           eTypeHasValue;

  case tsuki::Type::ObjCObject:
    return eTypeHasChildren | eTypeIsObjC | eTypeIsClass;
  case tsuki::Type::ObjCInterface:
    return eTypeHasChildren | eTypeIsObjC | eTypeIsClass;

  case tsuki::Type::Pointer:
    if (pointee_or_element_tsuki_type)
      pointee_or_element_tsuki_type->SetCompilerType(
          weak_from_this(), qual_type->getPointeeType().getAsOpaquePtr());
    return eTypeHasChildren | eTypeIsPointer | eTypeHasValue;

  case tsuki::Type::Record:
    if (qual_type->getAsCXXRecordDecl())
      return eTypeHasChildren | eTypeIsClass | eTypeIsCPlusPlus;
    else
      return eTypeHasChildren | eTypeIsStructUnion;
    break;
  case tsuki::Type::SubstTemplateTypeParm:
    return eTypeIsTemplate;
  case tsuki::Type::TemplateTypeParm:
    return eTypeIsTemplate;
  case tsuki::Type::TemplateSpecialization:
    return eTypeIsTemplate;

  case tsuki::Type::Typedef:
    return eTypeIsTypedef | GetType(llvm::cast<tsuki::TypedefType>(qual_type)
                                        ->getDecl()
                                        ->getUnderlyingType())
                                .GetTypeInfo(pointee_or_element_tsuki_type);
  case tsuki::Type::UnresolvedUsing:
    return 0;

  case tsuki::Type::ExtVector:
  case tsuki::Type::Vector: {
    uint32_t vector_type_flags = eTypeHasChildren | eTypeIsVector;
    const tsuki::VectorType *vector_type = llvm::dyn_cast<tsuki::VectorType>(
        qual_type->getCanonicalTypeInternal());
    if (!vector_type)
      return 0;

    QualType element_type = vector_type->getElementType();
    if (element_type.isNull())
      return 0;

    if (element_type->isIntegerType())
      vector_type_flags |= eTypeIsInteger;
    else if (element_type->isFloatingType())
      vector_type_flags |= eTypeIsFloat;
    return vector_type_flags;
  }
  default:
    return 0;
  }
  return 0;
}

lldb::LanguageType
TypeSystemTsuki::GetMinimumLanguage(lldb::opaque_compiler_type_t type) {
  if (!type)
    return lldb::eLanguageTypeC;

  // If the type is a reference, then resolve it to what it refers to first:
  tsuki::QualType qual_type(GetCanonicalQualType(type).getNonReferenceType());
  if (qual_type->isAnyPointerType()) {
    if (qual_type->isObjCObjectPointerType())
      return lldb::eLanguageTypeObjC;
    if (qual_type->getPointeeCXXRecordDecl())
      return lldb::eLanguageTypeC_plus_plus;

    tsuki::QualType pointee_type(qual_type->getPointeeType());
    if (pointee_type->getPointeeCXXRecordDecl())
      return lldb::eLanguageTypeC_plus_plus;
    if (pointee_type->isObjCObjectOrInterfaceType())
      return lldb::eLanguageTypeObjC;
    if (pointee_type->isObjCClassType())
      return lldb::eLanguageTypeObjC;
    if (pointee_type.getTypePtr() ==
        getASTContext().ObjCBuiltinIdTy.getTypePtr())
      return lldb::eLanguageTypeObjC;
  } else {
    if (qual_type->isObjCObjectOrInterfaceType())
      return lldb::eLanguageTypeObjC;
    if (qual_type->getAsCXXRecordDecl())
      return lldb::eLanguageTypeC_plus_plus;
    switch (qual_type->getTypeClass()) {
    default:
      break;
    case tsuki::Type::Builtin:
      switch (llvm::cast<tsuki::BuiltinType>(qual_type)->getKind()) {
      default:
      case tsuki::BuiltinType::Void:
      case tsuki::BuiltinType::Bool:
      case tsuki::BuiltinType::Char_U:
      case tsuki::BuiltinType::UChar:
      case tsuki::BuiltinType::WChar_U:
      case tsuki::BuiltinType::Char16:
      case tsuki::BuiltinType::Char32:
      case tsuki::BuiltinType::UShort:
      case tsuki::BuiltinType::UInt:
      case tsuki::BuiltinType::ULong:
      case tsuki::BuiltinType::ULongLong:
      case tsuki::BuiltinType::UInt128:
      case tsuki::BuiltinType::Char_S:
      case tsuki::BuiltinType::SChar:
      case tsuki::BuiltinType::WChar_S:
      case tsuki::BuiltinType::Short:
      case tsuki::BuiltinType::Int:
      case tsuki::BuiltinType::Long:
      case tsuki::BuiltinType::LongLong:
      case tsuki::BuiltinType::Int128:
      case tsuki::BuiltinType::Float:
      case tsuki::BuiltinType::Double:
      case tsuki::BuiltinType::LongDouble:
        break;

      case tsuki::BuiltinType::NullPtr:
        return eLanguageTypeC_plus_plus;

      case tsuki::BuiltinType::ObjCId:
      case tsuki::BuiltinType::ObjCClass:
      case tsuki::BuiltinType::ObjCSel:
        return eLanguageTypeObjC;

      case tsuki::BuiltinType::Dependent:
      case tsuki::BuiltinType::Overload:
      case tsuki::BuiltinType::BoundMember:
      case tsuki::BuiltinType::UnknownAny:
        break;
      }
      break;
    case tsuki::Type::Typedef:
      return GetType(llvm::cast<tsuki::TypedefType>(qual_type)
                         ->getDecl()
                         ->getUnderlyingType())
          .GetMinimumLanguage();
    }
  }
  return lldb::eLanguageTypeC;
}

lldb::TypeClass
TypeSystemTsuki::GetTypeClass(lldb::opaque_compiler_type_t type) {
  if (!type)
    return lldb::eTypeClassInvalid;

  tsuki::QualType qual_type =
      RemoveWrappingTypes(GetQualType(type), {tsuki::Type::Typedef});

  switch (qual_type->getTypeClass()) {
  case tsuki::Type::Atomic:
  case tsuki::Type::Auto:
  case tsuki::Type::CountAttributed:
  case tsuki::Type::Decltype:
  case tsuki::Type::Paren:
  case tsuki::Type::TypeOf:
  case tsuki::Type::TypeOfExpr:
  case tsuki::Type::Using:
  case tsuki::Type::PredefinedSugar:
    llvm_unreachable("Handled in RemoveWrappingTypes!");
  case tsuki::Type::UnaryTransform:
    break;
  case tsuki::Type::FunctionNoProto:
    return lldb::eTypeClassFunction;
  case tsuki::Type::FunctionProto:
    return lldb::eTypeClassFunction;
  case tsuki::Type::IncompleteArray:
    return lldb::eTypeClassArray;
  case tsuki::Type::VariableArray:
    return lldb::eTypeClassArray;
  case tsuki::Type::ConstantArray:
    return lldb::eTypeClassArray;
  case tsuki::Type::DependentSizedArray:
    return lldb::eTypeClassArray;
  case tsuki::Type::ArrayParameter:
    return lldb::eTypeClassArray;
  case tsuki::Type::DependentSizedExtVector:
    return lldb::eTypeClassVector;
  case tsuki::Type::DependentVector:
    return lldb::eTypeClassVector;
  case tsuki::Type::ExtVector:
    return lldb::eTypeClassVector;
  case tsuki::Type::Vector:
    return lldb::eTypeClassVector;
  case tsuki::Type::Builtin:
  // Ext-Int is just an integer type.
  case tsuki::Type::BitInt:
  case tsuki::Type::DependentBitInt:
  case tsuki::Type::OverflowBehavior:
    return lldb::eTypeClassBuiltin;
  case tsuki::Type::ObjCObjectPointer:
    return lldb::eTypeClassObjCObjectPointer;
  case tsuki::Type::BlockPointer:
    return lldb::eTypeClassBlockPointer;
  case tsuki::Type::Pointer:
    return lldb::eTypeClassPointer;
  case tsuki::Type::LValueReference:
    return lldb::eTypeClassReference;
  case tsuki::Type::RValueReference:
    return lldb::eTypeClassReference;
  case tsuki::Type::MemberPointer:
    return lldb::eTypeClassMemberPointer;
  case tsuki::Type::Complex:
    if (qual_type->isComplexType())
      return lldb::eTypeClassComplexFloat;
    else
      return lldb::eTypeClassComplexInteger;
  case tsuki::Type::ObjCObject:
    return lldb::eTypeClassObjCObject;
  case tsuki::Type::ObjCInterface:
    return lldb::eTypeClassObjCInterface;
  case tsuki::Type::Record: {
    const tsuki::RecordType *record_type =
        llvm::cast<tsuki::RecordType>(qual_type.getTypePtr());
    const tsuki::RecordDecl *record_decl = record_type->getDecl();
    if (record_decl->isUnion())
      return lldb::eTypeClassUnion;
    else if (record_decl->isStruct())
      return lldb::eTypeClassStruct;
    else
      return lldb::eTypeClassClass;
  } break;
  case tsuki::Type::Enum:
    return lldb::eTypeClassEnumeration;
  case tsuki::Type::Typedef:
    return lldb::eTypeClassTypedef;
  case tsuki::Type::UnresolvedUsing:
    break;

  case tsuki::Type::Attributed:
  case tsuki::Type::BTFTagAttributed:
    break;
  case tsuki::Type::TemplateTypeParm:
    break;
  case tsuki::Type::SubstTemplateTypeParm:
    break;
  case tsuki::Type::SubstTemplateTypeParmPack:
    break;
  case tsuki::Type::InjectedClassName:
    break;
  case tsuki::Type::DependentName:
    break;
  case tsuki::Type::PackExpansion:
    break;

  case tsuki::Type::TemplateSpecialization:
    break;
  case tsuki::Type::DeducedTemplateSpecialization:
    break;
  case tsuki::Type::Pipe:
    break;

  // pointer type decayed from an array or function type.
  case tsuki::Type::Decayed:
    break;
  case tsuki::Type::Adjusted:
    break;
  case tsuki::Type::ObjCTypeParam:
    break;

  case tsuki::Type::DependentAddressSpace:
    break;
  case tsuki::Type::MacroQualified:
    break;

  // Matrix types that we're not sure how to display at the moment.
  case tsuki::Type::ConstantMatrix:
  case tsuki::Type::DependentSizedMatrix:
    break;

  // We don't handle pack indexing yet
  case tsuki::Type::PackIndexing:
    break;

  case tsuki::Type::HLSLAttributedResource:
    break;
  case tsuki::Type::HLSLInlineSpirv:
    break;
  case tsuki::Type::SubstBuiltinTemplatePack:
    break;
  }
  // We don't know hot to display this type...
  return lldb::eTypeClassOther;
}

unsigned TypeSystemTsuki::GetTypeQualifiers(lldb::opaque_compiler_type_t type) {
  if (type)
    return GetQualType(type).getQualifiers().getCVRQualifiers();
  return 0;
}

// Creating related types

CompilerType
TypeSystemTsuki::GetArrayElementType(lldb::opaque_compiler_type_t type,
                                     ExecutionContextScope *exe_scope) {
  if (type) {
    tsuki::QualType qual_type(GetQualType(type));

    const tsuki::Type *array_eletype =
        qual_type.getTypePtr()->getArrayElementTypeNoTypeQual();

    if (!array_eletype)
      return CompilerType();

    return GetType(tsuki::QualType(array_eletype, 0));
  }
  return CompilerType();
}

CompilerType TypeSystemTsuki::GetArrayType(lldb::opaque_compiler_type_t type,
                                           uint64_t size) {
  if (type) {
    tsuki::QualType qual_type(GetCanonicalQualType(type));
    tsuki::ASTContext &ast_ctx = getASTContext();
    if (size != 0)
      return GetType(ast_ctx.getConstantArrayType(
          qual_type, llvm::APInt(64, size), nullptr,
          tsuki::ArraySizeModifier::Normal, 0));
    else
      return GetType(ast_ctx.getIncompleteArrayType(
          qual_type, tsuki::ArraySizeModifier::Normal, 0));
  }

  return CompilerType();
}

CompilerType
TypeSystemTsuki::GetCanonicalType(lldb::opaque_compiler_type_t type) {
  if (type)
    return GetType(GetCanonicalQualType(type));
  return CompilerType();
}

static tsuki::QualType GetFullyUnqualifiedType_Impl(tsuki::ASTContext *ast,
                                                    tsuki::QualType qual_type) {
  if (qual_type->isPointerType())
    qual_type = ast->getPointerType(
        GetFullyUnqualifiedType_Impl(ast, qual_type->getPointeeType()));
  else if (const ConstantArrayType *arr =
               ast->getAsConstantArrayType(qual_type)) {
    qual_type = ast->getConstantArrayType(
        GetFullyUnqualifiedType_Impl(ast, arr->getElementType()),
        arr->getSize(), arr->getSizeExpr(), arr->getSizeModifier(),
        arr->getIndexTypeQualifiers().getAsOpaqueValue());
  } else
    qual_type = qual_type.getUnqualifiedType();
  qual_type.removeLocalConst();
  qual_type.removeLocalRestrict();
  qual_type.removeLocalVolatile();
  return qual_type;
}

CompilerType
TypeSystemTsuki::GetFullyUnqualifiedType(lldb::opaque_compiler_type_t type) {
  if (type)
    return GetType(
        GetFullyUnqualifiedType_Impl(&getASTContext(), GetQualType(type)));
  return CompilerType();
}

CompilerType
TypeSystemTsuki::GetEnumerationIntegerType(lldb::opaque_compiler_type_t type) {
  if (type)
    return GetEnumerationIntegerType(GetType(GetCanonicalQualType(type)));
  return CompilerType();
}

int TypeSystemTsuki::GetFunctionArgumentCount(
    lldb::opaque_compiler_type_t type) {
  if (type) {
    const tsuki::FunctionProtoType *func =
        llvm::dyn_cast<tsuki::FunctionProtoType>(GetCanonicalQualType(type));
    if (func)
      return func->getNumParams();
  }
  return -1;
}

CompilerType TypeSystemTsuki::GetFunctionArgumentTypeAtIndex(
    lldb::opaque_compiler_type_t type, size_t idx) {
  if (type) {
    const tsuki::FunctionProtoType *func =
        llvm::dyn_cast<tsuki::FunctionProtoType>(GetQualType(type));
    if (func) {
      const uint32_t num_args = func->getNumParams();
      if (idx < num_args)
        return GetType(func->getParamType(idx));
    }
  }
  return CompilerType();
}

CompilerType
TypeSystemTsuki::GetFunctionReturnType(lldb::opaque_compiler_type_t type) {
  if (type) {
    tsuki::QualType qual_type(GetQualType(type));
    const tsuki::FunctionProtoType *func =
        llvm::dyn_cast<tsuki::FunctionProtoType>(qual_type.getTypePtr());
    if (func)
      return GetType(func->getReturnType());
  }
  return CompilerType();
}

size_t
TypeSystemTsuki::GetNumMemberFunctions(lldb::opaque_compiler_type_t type) {
  size_t num_functions = 0;
  if (type) {
    tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));
    switch (qual_type->getTypeClass()) {
    case tsuki::Type::Record:
      if (GetCompleteQualType(&getASTContext(), qual_type))
        if (const auto *cxx_record_decl = qual_type->getAsCXXRecordDecl())
          num_functions = std::distance(cxx_record_decl->method_begin(),
                                        cxx_record_decl->method_end());
      break;

    case tsuki::Type::ObjCObjectPointer: {
      const tsuki::ObjCObjectPointerType *objc_class_type =
          qual_type->castAs<tsuki::ObjCObjectPointerType>();
      const tsuki::ObjCInterfaceType *objc_interface_type =
          objc_class_type->getInterfaceType();
      if (objc_interface_type &&
          GetCompleteType(static_cast<lldb::opaque_compiler_type_t>(
              const_cast<tsuki::ObjCInterfaceType *>(objc_interface_type)))) {
        tsuki::ObjCInterfaceDecl *class_interface_decl =
            objc_interface_type->getDecl();
        if (class_interface_decl) {
          num_functions = std::distance(class_interface_decl->meth_begin(),
                                        class_interface_decl->meth_end());
        }
      }
      break;
    }

    case tsuki::Type::ObjCObject:
    case tsuki::Type::ObjCInterface:
      if (GetCompleteType(type)) {
        const tsuki::ObjCObjectType *objc_class_type =
            llvm::dyn_cast<tsuki::ObjCObjectType>(qual_type.getTypePtr());
        if (objc_class_type) {
          tsuki::ObjCInterfaceDecl *class_interface_decl =
              objc_class_type->getInterface();
          if (class_interface_decl)
            num_functions = std::distance(class_interface_decl->meth_begin(),
                                          class_interface_decl->meth_end());
        }
      }
      break;

    default:
      break;
    }
  }
  return num_functions;
}

TypeMemberFunctionImpl
TypeSystemTsuki::GetMemberFunctionAtIndex(lldb::opaque_compiler_type_t type,
                                          size_t idx) {
  std::string name;
  MemberFunctionKind kind(MemberFunctionKind::eMemberFunctionKindUnknown);
  CompilerType tsuki_type;
  CompilerDecl tsuki_decl;
  if (type) {
    tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));
    switch (qual_type->getTypeClass()) {
    case tsuki::Type::Record:
      if (GetCompleteQualType(&getASTContext(), qual_type)) {
        if (const auto *cxx_record_decl = qual_type->getAsCXXRecordDecl()) {
          auto method_iter = cxx_record_decl->method_begin();
          auto method_end = cxx_record_decl->method_end();
          if (idx <
              static_cast<size_t>(std::distance(method_iter, method_end))) {
            std::advance(method_iter, idx);
            tsuki::CXXMethodDecl *cxx_method_decl =
                method_iter->getCanonicalDecl();
            if (cxx_method_decl) {
              name = cxx_method_decl->getDeclName().getAsString();
              if (cxx_method_decl->isStatic())
                kind = lldb::eMemberFunctionKindStaticMethod;
              else if (llvm::isa<tsuki::CXXConstructorDecl>(cxx_method_decl))
                kind = lldb::eMemberFunctionKindConstructor;
              else if (llvm::isa<tsuki::CXXDestructorDecl>(cxx_method_decl))
                kind = lldb::eMemberFunctionKindDestructor;
              else
                kind = lldb::eMemberFunctionKindInstanceMethod;
              tsuki_type = GetType(cxx_method_decl->getType());
              tsuki_decl = GetCompilerDecl(cxx_method_decl);
            }
          }
        }
      }
      break;

    case tsuki::Type::ObjCObjectPointer: {
      const tsuki::ObjCObjectPointerType *objc_class_type =
          qual_type->castAs<tsuki::ObjCObjectPointerType>();
      const tsuki::ObjCInterfaceType *objc_interface_type =
          objc_class_type->getInterfaceType();
      if (objc_interface_type &&
          GetCompleteType(static_cast<lldb::opaque_compiler_type_t>(
              const_cast<tsuki::ObjCInterfaceType *>(objc_interface_type)))) {
        tsuki::ObjCInterfaceDecl *class_interface_decl =
            objc_interface_type->getDecl();
        if (class_interface_decl) {
          auto method_iter = class_interface_decl->meth_begin();
          auto method_end = class_interface_decl->meth_end();
          if (idx <
              static_cast<size_t>(std::distance(method_iter, method_end))) {
            std::advance(method_iter, idx);
            tsuki::ObjCMethodDecl *objc_method_decl =
                method_iter->getCanonicalDecl();
            if (objc_method_decl) {
              tsuki_decl = GetCompilerDecl(objc_method_decl);
              name = objc_method_decl->getSelector().getAsString();
              if (objc_method_decl->isClassMethod())
                kind = lldb::eMemberFunctionKindStaticMethod;
              else
                kind = lldb::eMemberFunctionKindInstanceMethod;
            }
          }
        }
      }
      break;
    }

    case tsuki::Type::ObjCObject:
    case tsuki::Type::ObjCInterface:
      if (GetCompleteType(type)) {
        const tsuki::ObjCObjectType *objc_class_type =
            llvm::dyn_cast<tsuki::ObjCObjectType>(qual_type.getTypePtr());
        if (objc_class_type) {
          tsuki::ObjCInterfaceDecl *class_interface_decl =
              objc_class_type->getInterface();
          if (class_interface_decl) {
            auto method_iter = class_interface_decl->meth_begin();
            auto method_end = class_interface_decl->meth_end();
            if (idx <
                static_cast<size_t>(std::distance(method_iter, method_end))) {
              std::advance(method_iter, idx);
              tsuki::ObjCMethodDecl *objc_method_decl =
                  method_iter->getCanonicalDecl();
              if (objc_method_decl) {
                tsuki_decl = GetCompilerDecl(objc_method_decl);
                name = objc_method_decl->getSelector().getAsString();
                if (objc_method_decl->isClassMethod())
                  kind = lldb::eMemberFunctionKindStaticMethod;
                else
                  kind = lldb::eMemberFunctionKindInstanceMethod;
              }
            }
          }
        }
      }
      break;

    default:
      break;
    }
  }

  if (kind == eMemberFunctionKindUnknown)
    return TypeMemberFunctionImpl();
  else
    return TypeMemberFunctionImpl(tsuki_type, tsuki_decl, name, kind);
}

CompilerType
TypeSystemTsuki::GetNonReferenceType(lldb::opaque_compiler_type_t type) {
  if (type)
    return GetType(GetQualType(type).getNonReferenceType());
  return CompilerType();
}

CompilerType
TypeSystemTsuki::GetPointeeType(lldb::opaque_compiler_type_t type) {
  if (type) {
    tsuki::QualType qual_type(GetQualType(type));
    return GetType(qual_type.getTypePtr()->getPointeeType());
  }
  return CompilerType();
}

CompilerType
TypeSystemTsuki::GetPointerType(lldb::opaque_compiler_type_t type) {
  if (type) {
    tsuki::QualType qual_type(GetQualType(type));

    switch (qual_type.getDesugaredType(getASTContext())->getTypeClass()) {
    case tsuki::Type::ObjCObject:
    case tsuki::Type::ObjCInterface:
      return GetType(getASTContext().getObjCObjectPointerType(qual_type));

    default:
      return GetType(getASTContext().getPointerType(qual_type));
    }
  }
  return CompilerType();
}

CompilerType
TypeSystemTsuki::GetLValueReferenceType(lldb::opaque_compiler_type_t type) {
  if (type)
    return GetType(getASTContext().getLValueReferenceType(GetQualType(type)));
  else
    return CompilerType();
}

CompilerType
TypeSystemTsuki::GetRValueReferenceType(lldb::opaque_compiler_type_t type) {
  if (type)
    return GetType(getASTContext().getRValueReferenceType(GetQualType(type)));
  else
    return CompilerType();
}

CompilerType TypeSystemTsuki::GetAtomicType(lldb::opaque_compiler_type_t type) {
  if (!type)
    return CompilerType();
  return GetType(getASTContext().getAtomicType(GetQualType(type)));
}

CompilerType
TypeSystemTsuki::AddConstModifier(lldb::opaque_compiler_type_t type) {
  if (type) {
    tsuki::QualType result(GetQualType(type));
    result.addConst();
    return GetType(result);
  }
  return CompilerType();
}

CompilerType
TypeSystemTsuki::AddPtrAuthModifier(lldb::opaque_compiler_type_t type,
                                    uint32_t payload) {
  if (type) {
    tsuki::ASTContext &tsuki_ast = getASTContext();
    auto pauth = PointerAuthQualifier::fromOpaqueValue(payload);
    tsuki::QualType result =
        tsuki_ast.getPointerAuthType(GetQualType(type), pauth);
    return GetType(result);
  }
  return CompilerType();
}

CompilerType
TypeSystemTsuki::AddVolatileModifier(lldb::opaque_compiler_type_t type) {
  if (type) {
    tsuki::QualType result(GetQualType(type));
    result.addVolatile();
    return GetType(result);
  }
  return CompilerType();
}

CompilerType
TypeSystemTsuki::AddRestrictModifier(lldb::opaque_compiler_type_t type) {
  if (type) {
    tsuki::QualType result(GetQualType(type));
    result.addRestrict();
    return GetType(result);
  }
  return CompilerType();
}

CompilerType TypeSystemTsuki::CreateTypedef(
    lldb::opaque_compiler_type_t type, const char *typedef_name,
    const CompilerDeclContext &compiler_decl_ctx, uint32_t payload) {
  if (type && typedef_name && typedef_name[0]) {
    tsuki::ASTContext &tsuki_ast = getASTContext();
    tsuki::QualType qual_type(GetQualType(type));

    tsuki::DeclContext *decl_ctx =
        TypeSystemTsuki::DeclContextGetAsDeclContext(compiler_decl_ctx);
    if (!decl_ctx)
      decl_ctx = getASTContext().getTranslationUnitDecl();

    tsuki::TypedefDecl *decl =
        tsuki::TypedefDecl::CreateDeserialized(tsuki_ast, GlobalDeclID());
    decl->setDeclContext(decl_ctx);
    decl->setDeclName(&tsuki_ast.Idents.get(typedef_name));
    decl->setTypeSourceInfo(tsuki_ast.getTrivialTypeSourceInfo(qual_type));
    decl_ctx->addDecl(decl);
    SetOwningModule(decl, TypePayloadTsuki(payload).GetOwningModule());

    tsuki::TagDecl *tdecl = nullptr;
    if (!qual_type.isNull()) {
      if (const tsuki::RecordType *rt = qual_type->getAs<tsuki::RecordType>())
        tdecl = rt->getDecl();
      if (const tsuki::EnumType *et = qual_type->getAs<tsuki::EnumType>())
        tdecl = et->getDecl();
    }

    // Check whether this declaration is an anonymous struct, union, or enum,
    // hidden behind a typedef. If so, we try to check whether we have a
    // typedef tag to attach to the original record declaration
    if (tdecl && !tdecl->getIdentifier() && !tdecl->getTypedefNameForAnonDecl())
      tdecl->setTypedefNameForAnonDecl(decl);

    decl->setAccess(tsuki::AS_public);

    // Get a uniqued tsuki::QualType for the typedef decl type
    NestedNameSpecifier Qualifier =
        tsuki::TypeName::getFullyQualifiedDeclaredContext(tsuki_ast, decl);
    return GetType(
        tsuki_ast.getTypedefType(ElaboratedTypeKeyword::None, Qualifier, decl));
  }
  return CompilerType();
}

CompilerType
TypeSystemTsuki::GetTypedefedType(lldb::opaque_compiler_type_t type) {
  if (type) {
    const tsuki::TypedefType *typedef_type = llvm::dyn_cast<tsuki::TypedefType>(
        RemoveWrappingTypes(GetQualType(type), {tsuki::Type::Typedef}));
    if (typedef_type)
      return GetType(typedef_type->getDecl()->getUnderlyingType());
  }
  return CompilerType();
}

// Create related types using the current type's AST

CompilerType TypeSystemTsuki::GetBasicTypeFromAST(lldb::BasicType basic_type) {
  return TypeSystemTsuki::GetBasicType(basic_type);
}

CompilerType TypeSystemTsuki::CreateGenericFunctionPrototype() {
  tsuki::ASTContext &ast = getASTContext();
  const FunctionType::ExtInfo generic_ext_info(
    /*noReturn=*/false,
    /*hasRegParm=*/false,
    /*regParm=*/0,
    CallingConv::CC_C,
    /*producesResult=*/false,
    /*noCallerSavedRegs=*/false,
    /*NoCfCheck=*/false,
    /*cmseNSCall=*/false);
  QualType func_type = ast.getFunctionNoProtoType(ast.VoidTy, generic_ext_info);
  return GetType(func_type);
}
// Exploring the type

const llvm::fltSemantics &
TypeSystemTsuki::GetFloatTypeSemantics(size_t byte_size, lldb::Format format) {
  tsuki::ASTContext &ast = getASTContext();
  const size_t bit_size = byte_size * 8;
  if (bit_size == ast.getTypeSize(ast.FloatTy))
    return ast.getFloatTypeSemantics(ast.FloatTy);
  else if (bit_size == ast.getTypeSize(ast.DoubleTy))
    return ast.getFloatTypeSemantics(ast.DoubleTy);
  else if (format == eFormatFloat128 &&
           bit_size == ast.getTypeSize(ast.Float128Ty))
    return ast.getFloatTypeSemantics(ast.Float128Ty);
  else if (bit_size == ast.getTypeSize(ast.LongDoubleTy) ||
           bit_size == llvm::APFloat::semanticsSizeInBits(
                           ast.getFloatTypeSemantics(ast.LongDoubleTy)))
    return ast.getFloatTypeSemantics(ast.LongDoubleTy);
  else if (bit_size == ast.getTypeSize(ast.HalfTy))
    return ast.getFloatTypeSemantics(ast.HalfTy);
  else if (bit_size == ast.getTypeSize(ast.Float128Ty))
    return ast.getFloatTypeSemantics(ast.Float128Ty);
  return llvm::APFloatBase::Bogus();
}

llvm::Expected<uint64_t>
TypeSystemTsuki::GetObjCBitSize(QualType qual_type,
                                ExecutionContextScope *exe_scope) {
  assert(qual_type->isObjCObjectOrInterfaceType());
  ExecutionContext exe_ctx(exe_scope);
  if (Process *process = exe_ctx.GetProcessPtr()) {
    if (ObjTSukiuageRuntime *objc_runtime =
            ObjTSukiuageRuntime::Get(*process)) {
      if (std::optional<uint64_t> bit_size =
              objc_runtime->GetTypeBitSize(GetType(qual_type)))
        return *bit_size;
    }
  } else {
    static bool g_printed = false;
    if (!g_printed) {
      StreamString s;
      DumpTypeDescription(qual_type.getAsOpaquePtr(), s);

      llvm::outs() << "warning: trying to determine the size of type ";
      llvm::outs() << s.GetString() << "\n";
      llvm::outs() << "without a valid ExecutionContext. this is not "
                      "reliable. please file a bug against LLDB.\n";
      llvm::outs() << "backtrace:\n";
      llvm::sys::PrintStackTrace(llvm::outs());
      llvm::outs() << "\n";
      g_printed = true;
    }
  }

  return getASTContext().getTypeSize(qual_type) +
         getASTContext().getTypeSize(getASTContext().ObjCBuiltinClassTy);
}

llvm::Expected<uint64_t>
TypeSystemTsuki::GetBitSize(lldb::opaque_compiler_type_t type,
                            ExecutionContextScope *exe_scope) {
  const bool base_name_only = true;
  if (!GetCompleteType(type))
    return llvm::createStringError(
        "could not complete type %s",
        GetTypeName(type, base_name_only).AsCString(""));

  tsuki::QualType qual_type(GetCanonicalQualType(type));
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::ConstantArray:
  case tsuki::Type::FunctionProto:
  case tsuki::Type::Record:
    return getASTContext().getTypeSize(qual_type);
  case tsuki::Type::ObjCInterface:
  case tsuki::Type::ObjCObject:
    return GetObjCBitSize(qual_type, exe_scope);
  case tsuki::Type::IncompleteArray: {
    const uint64_t bit_size = getASTContext().getTypeSize(qual_type);
    if (bit_size == 0)
      return getASTContext().getTypeSize(
          qual_type->getArrayElementTypeNoTypeQual()
              ->getCanonicalTypeUnqualified());

    return bit_size;
  }
  default:
    if (const uint64_t bit_size = getASTContext().getTypeSize(qual_type))
      return bit_size;
  }

  return llvm::createStringError(
      "could not get size of type %s",
      GetTypeName(type, base_name_only).AsCString(""));
}

std::optional<size_t>
TypeSystemTsuki::GetTypeBitAlign(lldb::opaque_compiler_type_t type,
                                 ExecutionContextScope *exe_scope) {
  if (GetCompleteType(type))
    return getASTContext().getTypeAlign(GetQualType(type));
  return {};
}

lldb::Encoding TypeSystemTsuki::GetEncoding(lldb::opaque_compiler_type_t type) {
  if (!type)
    return lldb::eEncodingInvalid;

  tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));

  switch (qual_type->getTypeClass()) {
  case tsuki::Type::Atomic:
  case tsuki::Type::Auto:
  case tsuki::Type::CountAttributed:
  case tsuki::Type::Decltype:
  case tsuki::Type::Paren:
  case tsuki::Type::Typedef:
  case tsuki::Type::TypeOf:
  case tsuki::Type::TypeOfExpr:
  case tsuki::Type::Using:
  case tsuki::Type::PredefinedSugar:
    llvm_unreachable("Handled in RemoveWrappingTypes!");

  case tsuki::Type::UnaryTransform:
    break;

  case tsuki::Type::FunctionNoProto:
  case tsuki::Type::FunctionProto:
    return lldb::eEncodingUint;

  case tsuki::Type::IncompleteArray:
  case tsuki::Type::VariableArray:
  case tsuki::Type::ArrayParameter:
    break;

  case tsuki::Type::ConstantArray:
    break;

  case tsuki::Type::DependentVector:
  case tsuki::Type::ExtVector:
  case tsuki::Type::Vector:
    break;

  case tsuki::Type::BitInt:
  case tsuki::Type::DependentBitInt:
  case tsuki::Type::OverflowBehavior:
    return qual_type->isUnsignedIntegerType() ? lldb::eEncodingUint
                                              : lldb::eEncodingSint;

  case tsuki::Type::Builtin:
    switch (llvm::cast<tsuki::BuiltinType>(qual_type)->getKind()) {
    case tsuki::BuiltinType::Void:
      break;

    case tsuki::BuiltinType::Char_S:
    case tsuki::BuiltinType::SChar:
    case tsuki::BuiltinType::WChar_S:
    case tsuki::BuiltinType::Short:
    case tsuki::BuiltinType::Int:
    case tsuki::BuiltinType::Long:
    case tsuki::BuiltinType::LongLong:
    case tsuki::BuiltinType::Int128:
      return lldb::eEncodingSint;

    case tsuki::BuiltinType::Bool:
    case tsuki::BuiltinType::Char_U:
    case tsuki::BuiltinType::UChar:
    case tsuki::BuiltinType::WChar_U:
    case tsuki::BuiltinType::Char8:
    case tsuki::BuiltinType::Char16:
    case tsuki::BuiltinType::Char32:
    case tsuki::BuiltinType::UShort:
    case tsuki::BuiltinType::UInt:
    case tsuki::BuiltinType::ULong:
    case tsuki::BuiltinType::ULongLong:
    case tsuki::BuiltinType::UInt128:
      return lldb::eEncodingUint;

    // Fixed point types. Note that they are currently ignored.
    case tsuki::BuiltinType::ShortAccum:
    case tsuki::BuiltinType::Accum:
    case tsuki::BuiltinType::LongAccum:
    case tsuki::BuiltinType::UShortAccum:
    case tsuki::BuiltinType::UAccum:
    case tsuki::BuiltinType::ULongAccum:
    case tsuki::BuiltinType::ShortFract:
    case tsuki::BuiltinType::Fract:
    case tsuki::BuiltinType::LongFract:
    case tsuki::BuiltinType::UShortFract:
    case tsuki::BuiltinType::UFract:
    case tsuki::BuiltinType::ULongFract:
    case tsuki::BuiltinType::SatShortAccum:
    case tsuki::BuiltinType::SatAccum:
    case tsuki::BuiltinType::SatLongAccum:
    case tsuki::BuiltinType::SatUShortAccum:
    case tsuki::BuiltinType::SatUAccum:
    case tsuki::BuiltinType::SatULongAccum:
    case tsuki::BuiltinType::SatShortFract:
    case tsuki::BuiltinType::SatFract:
    case tsuki::BuiltinType::SatLongFract:
    case tsuki::BuiltinType::SatUShortFract:
    case tsuki::BuiltinType::SatUFract:
    case tsuki::BuiltinType::SatULongFract:
      break;

    case tsuki::BuiltinType::Half:
    case tsuki::BuiltinType::Float:
    case tsuki::BuiltinType::Float16:
    case tsuki::BuiltinType::Float128:
    case tsuki::BuiltinType::Double:
    case tsuki::BuiltinType::LongDouble:
    case tsuki::BuiltinType::BFloat16:
    case tsuki::BuiltinType::Ibm128:
      return lldb::eEncodingIEEE754;

    case tsuki::BuiltinType::ObjCClass:
    case tsuki::BuiltinType::ObjCId:
    case tsuki::BuiltinType::ObjCSel:
      return lldb::eEncodingUint;

    case tsuki::BuiltinType::NullPtr:
      return lldb::eEncodingUint;

    case tsuki::BuiltinType::Kind::ARCUnbridgedCast:
    case tsuki::BuiltinType::Kind::BoundMember:
    case tsuki::BuiltinType::Kind::BuiltinFn:
    case tsuki::BuiltinType::Kind::Dependent:
    case tsuki::BuiltinType::Kind::OCLClkEvent:
    case tsuki::BuiltinType::Kind::OCLEvent:
    case tsuki::BuiltinType::Kind::OCLImage1dRO:
    case tsuki::BuiltinType::Kind::OCLImage1dWO:
    case tsuki::BuiltinType::Kind::OCLImage1dRW:
    case tsuki::BuiltinType::Kind::OCLImage1dArrayRO:
    case tsuki::BuiltinType::Kind::OCLImage1dArrayWO:
    case tsuki::BuiltinType::Kind::OCLImage1dArrayRW:
    case tsuki::BuiltinType::Kind::OCLImage1dBufferRO:
    case tsuki::BuiltinType::Kind::OCLImage1dBufferWO:
    case tsuki::BuiltinType::Kind::OCLImage1dBufferRW:
    case tsuki::BuiltinType::Kind::OCLImage2dRO:
    case tsuki::BuiltinType::Kind::OCLImage2dWO:
    case tsuki::BuiltinType::Kind::OCLImage2dRW:
    case tsuki::BuiltinType::Kind::OCLImage2dArrayRO:
    case tsuki::BuiltinType::Kind::OCLImage2dArrayWO:
    case tsuki::BuiltinType::Kind::OCLImage2dArrayRW:
    case tsuki::BuiltinType::Kind::OCLImage2dArrayDepthRO:
    case tsuki::BuiltinType::Kind::OCLImage2dArrayDepthWO:
    case tsuki::BuiltinType::Kind::OCLImage2dArrayDepthRW:
    case tsuki::BuiltinType::Kind::OCLImage2dArrayMSAARO:
    case tsuki::BuiltinType::Kind::OCLImage2dArrayMSAAWO:
    case tsuki::BuiltinType::Kind::OCLImage2dArrayMSAARW:
    case tsuki::BuiltinType::Kind::OCLImage2dArrayMSAADepthRO:
    case tsuki::BuiltinType::Kind::OCLImage2dArrayMSAADepthWO:
    case tsuki::BuiltinType::Kind::OCLImage2dArrayMSAADepthRW:
    case tsuki::BuiltinType::Kind::OCLImage2dDepthRO:
    case tsuki::BuiltinType::Kind::OCLImage2dDepthWO:
    case tsuki::BuiltinType::Kind::OCLImage2dDepthRW:
    case tsuki::BuiltinType::Kind::OCLImage2dMSAARO:
    case tsuki::BuiltinType::Kind::OCLImage2dMSAAWO:
    case tsuki::BuiltinType::Kind::OCLImage2dMSAARW:
    case tsuki::BuiltinType::Kind::OCLImage2dMSAADepthRO:
    case tsuki::BuiltinType::Kind::OCLImage2dMSAADepthWO:
    case tsuki::BuiltinType::Kind::OCLImage2dMSAADepthRW:
    case tsuki::BuiltinType::Kind::OCLImage3dRO:
    case tsuki::BuiltinType::Kind::OCLImage3dWO:
    case tsuki::BuiltinType::Kind::OCLImage3dRW:
    case tsuki::BuiltinType::Kind::OCLQueue:
    case tsuki::BuiltinType::Kind::OCLReserveID:
    case tsuki::BuiltinType::Kind::OCLSampler:
    case tsuki::BuiltinType::Kind::HLSLResource:
    case tsuki::BuiltinType::Kind::ArraySection:
    case tsuki::BuiltinType::Kind::OMPArrayShaping:
    case tsuki::BuiltinType::Kind::OMPIterator:
    case tsuki::BuiltinType::Kind::Overload:
    case tsuki::BuiltinType::Kind::PseudoObject:
    case tsuki::BuiltinType::Kind::UnknownAny:
      break;

    case tsuki::BuiltinType::OCLIntelSubgroupAVCMcePayload:
    case tsuki::BuiltinType::OCLIntelSubgroupAVCImePayload:
    case tsuki::BuiltinType::OCLIntelSubgroupAVCRefPayload:
    case tsuki::BuiltinType::OCLIntelSubgroupAVCSicPayload:
    case tsuki::BuiltinType::OCLIntelSubgroupAVCMceResult:
    case tsuki::BuiltinType::OCLIntelSubgroupAVCImeResult:
    case tsuki::BuiltinType::OCLIntelSubgroupAVCRefResult:
    case tsuki::BuiltinType::OCLIntelSubgroupAVCSicResult:
    case tsuki::BuiltinType::OCLIntelSubgroupAVCImeResultSingleReferenceStreamout:
    case tsuki::BuiltinType::OCLIntelSubgroupAVCImeResultDualReferenceStreamout:
    case tsuki::BuiltinType::OCLIntelSubgroupAVCImeSingleReferenceStreamin:
    case tsuki::BuiltinType::OCLIntelSubgroupAVCImeDualReferenceStreamin:
      break;

    // PowerPC -- Matrix Multiply Assist
    case tsuki::BuiltinType::VectorPair:
    case tsuki::BuiltinType::VectorQuad:
    case tsuki::BuiltinType::DMR1024:
    case tsuki::BuiltinType::DMR2048:
      break;

    // ARM -- Scalable Vector Extension
#define SVE_TYPE(Name, Id, SingletonId) case tsuki::BuiltinType::Id:
#include "tsuki/Basic/AArch64ACLETypes.def"
      break;

    // RISC-V V builtin types.
#define RVV_TYPE(Name, Id, SingletonId) case tsuki::BuiltinType::Id:
#include "tsuki/Basic/RISCVVTypes.def"
      break;

    // WebAssembly builtin types.
    case tsuki::BuiltinType::WasmExternRef:
      break;

    case tsuki::BuiltinType::IncompleteMatrixIdx:
      break;

    case tsuki::BuiltinType::UnresolvedTemplate:
      break;

    // AMD GPU builtin types.
#define AMDGPU_TYPE(Name, Id, SingletonId, Width, Align)                       \
  case tsuki::BuiltinType::Id:
#include "tsuki/Basic/AMDGPUTypes.def"
      break;
    }
    break;
  // All pointer types are represented as unsigned integer encodings. We may
  // nee to add a eEncodingPointer if we ever need to know the difference
  case tsuki::Type::ObjCObjectPointer:
  case tsuki::Type::BlockPointer:
  case tsuki::Type::Pointer:
  case tsuki::Type::LValueReference:
  case tsuki::Type::RValueReference:
  case tsuki::Type::MemberPointer:
    return lldb::eEncodingUint;
  case tsuki::Type::Complex: {
    lldb::Encoding encoding = lldb::eEncodingIEEE754;
    if (qual_type->isComplexType())
      encoding = lldb::eEncodingIEEE754;
    else {
      const tsuki::ComplexType *complex_type =
          qual_type->getAsComplexIntegerType();
      if (complex_type)
        encoding = GetType(complex_type->getElementType()).GetEncoding();
      else
        encoding = lldb::eEncodingSint;
    }
    return encoding;
  }

  case tsuki::Type::ObjCInterface:
    break;
  case tsuki::Type::Record:
    break;
  case tsuki::Type::Enum:
    return qual_type->isUnsignedIntegerOrEnumerationType()
               ? lldb::eEncodingUint
               : lldb::eEncodingSint;
  case tsuki::Type::DependentSizedArray:
  case tsuki::Type::DependentSizedExtVector:
  case tsuki::Type::UnresolvedUsing:
  case tsuki::Type::Attributed:
  case tsuki::Type::BTFTagAttributed:
  case tsuki::Type::TemplateTypeParm:
  case tsuki::Type::SubstTemplateTypeParm:
  case tsuki::Type::SubstTemplateTypeParmPack:
  case tsuki::Type::InjectedClassName:
  case tsuki::Type::DependentName:
  case tsuki::Type::PackExpansion:
  case tsuki::Type::ObjCObject:

  case tsuki::Type::TemplateSpecialization:
  case tsuki::Type::DeducedTemplateSpecialization:
  case tsuki::Type::Adjusted:
  case tsuki::Type::Pipe:
    break;

  // pointer type decayed from an array or function type.
  case tsuki::Type::Decayed:
    break;
  case tsuki::Type::ObjCTypeParam:
    break;

  case tsuki::Type::DependentAddressSpace:
    break;
  case tsuki::Type::MacroQualified:
    break;

  case tsuki::Type::ConstantMatrix:
  case tsuki::Type::DependentSizedMatrix:
    break;

  // We don't handle pack indexing yet
  case tsuki::Type::PackIndexing:
    break;

  case tsuki::Type::HLSLAttributedResource:
    break;
  case tsuki::Type::HLSLInlineSpirv:
    break;
  case tsuki::Type::SubstBuiltinTemplatePack:
    break;
  }

  return lldb::eEncodingInvalid;
}

lldb::Format TypeSystemTsuki::GetFormat(lldb::opaque_compiler_type_t type) {
  if (!type)
    return lldb::eFormatDefault;

  tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));

  switch (qual_type->getTypeClass()) {
  case tsuki::Type::Atomic:
  case tsuki::Type::Auto:
  case tsuki::Type::CountAttributed:
  case tsuki::Type::Decltype:
  case tsuki::Type::Paren:
  case tsuki::Type::Typedef:
  case tsuki::Type::TypeOf:
  case tsuki::Type::TypeOfExpr:
  case tsuki::Type::Using:
  case tsuki::Type::PredefinedSugar:
    llvm_unreachable("Handled in RemoveWrappingTypes!");
  case tsuki::Type::UnaryTransform:
    break;

  case tsuki::Type::FunctionNoProto:
  case tsuki::Type::FunctionProto:
    break;

  case tsuki::Type::IncompleteArray:
  case tsuki::Type::VariableArray:
  case tsuki::Type::ArrayParameter:
    break;

  case tsuki::Type::ConstantArray:
    return lldb::eFormatVoid; // no value

  case tsuki::Type::DependentVector:
  case tsuki::Type::ExtVector:
  case tsuki::Type::Vector:
    break;

  case tsuki::Type::BitInt:
  case tsuki::Type::DependentBitInt:
  case tsuki::Type::OverflowBehavior:
    return qual_type->isUnsignedIntegerType() ? lldb::eFormatUnsigned
                                              : lldb::eFormatDecimal;

  case tsuki::Type::Builtin:
    switch (llvm::cast<tsuki::BuiltinType>(qual_type)->getKind()) {
    case tsuki::BuiltinType::UnknownAny:
    case tsuki::BuiltinType::Void:
    case tsuki::BuiltinType::BoundMember:
      break;

    case tsuki::BuiltinType::Bool:
      return lldb::eFormatBoolean;
    case tsuki::BuiltinType::Char_S:
    case tsuki::BuiltinType::SChar:
    case tsuki::BuiltinType::WChar_S:
    case tsuki::BuiltinType::Char_U:
    case tsuki::BuiltinType::UChar:
    case tsuki::BuiltinType::WChar_U:
      return lldb::eFormatChar;
    case tsuki::BuiltinType::Char8:
      return lldb::eFormatUnicode8;
    case tsuki::BuiltinType::Char16:
      return lldb::eFormatUnicode16;
    case tsuki::BuiltinType::Char32:
      return lldb::eFormatUnicode32;
    case tsuki::BuiltinType::UShort:
      return lldb::eFormatUnsigned;
    case tsuki::BuiltinType::Short:
      return lldb::eFormatDecimal;
    case tsuki::BuiltinType::UInt:
      return lldb::eFormatUnsigned;
    case tsuki::BuiltinType::Int:
      return lldb::eFormatDecimal;
    case tsuki::BuiltinType::ULong:
      return lldb::eFormatUnsigned;
    case tsuki::BuiltinType::Long:
      return lldb::eFormatDecimal;
    case tsuki::BuiltinType::ULongLong:
      return lldb::eFormatUnsigned;
    case tsuki::BuiltinType::LongLong:
      return lldb::eFormatDecimal;
    case tsuki::BuiltinType::UInt128:
      return lldb::eFormatUnsigned;
    case tsuki::BuiltinType::Int128:
      return lldb::eFormatDecimal;
    case tsuki::BuiltinType::Half:
    case tsuki::BuiltinType::Float:
    case tsuki::BuiltinType::Double:
    case tsuki::BuiltinType::LongDouble:
      return lldb::eFormatFloat;
    case tsuki::BuiltinType::Float128:
      return lldb::eFormatFloat128;
    default:
      return lldb::eFormatHex;
    }
    break;
  case tsuki::Type::ObjCObjectPointer:
    return lldb::eFormatHex;
  case tsuki::Type::BlockPointer:
    return lldb::eFormatHex;
  case tsuki::Type::Pointer:
    return lldb::eFormatHex;
  case tsuki::Type::LValueReference:
  case tsuki::Type::RValueReference:
    return lldb::eFormatHex;
  case tsuki::Type::MemberPointer:
    return lldb::eFormatHex;
  case tsuki::Type::Complex: {
    if (qual_type->isComplexType())
      return lldb::eFormatComplex;
    else
      return lldb::eFormatComplexInteger;
  }
  case tsuki::Type::ObjCInterface:
    break;
  case tsuki::Type::Record:
    break;
  case tsuki::Type::Enum:
    return lldb::eFormatEnum;
  case tsuki::Type::DependentSizedArray:
  case tsuki::Type::DependentSizedExtVector:
  case tsuki::Type::UnresolvedUsing:
  case tsuki::Type::Attributed:
  case tsuki::Type::BTFTagAttributed:
  case tsuki::Type::TemplateTypeParm:
  case tsuki::Type::SubstTemplateTypeParm:
  case tsuki::Type::SubstTemplateTypeParmPack:
  case tsuki::Type::InjectedClassName:
  case tsuki::Type::DependentName:
  case tsuki::Type::PackExpansion:
  case tsuki::Type::ObjCObject:

  case tsuki::Type::TemplateSpecialization:
  case tsuki::Type::DeducedTemplateSpecialization:
  case tsuki::Type::Adjusted:
  case tsuki::Type::Pipe:
    break;

  // pointer type decayed from an array or function type.
  case tsuki::Type::Decayed:
    break;
  case tsuki::Type::ObjCTypeParam:
    break;

  case tsuki::Type::DependentAddressSpace:
    break;
  case tsuki::Type::MacroQualified:
    break;

  // Matrix types we're not sure how to display yet.
  case tsuki::Type::ConstantMatrix:
  case tsuki::Type::DependentSizedMatrix:
    break;

  // We don't handle pack indexing yet
  case tsuki::Type::PackIndexing:
    break;

  case tsuki::Type::HLSLAttributedResource:
    break;
  case tsuki::Type::HLSLInlineSpirv:
    break;
  case tsuki::Type::SubstBuiltinTemplatePack:
    break;
  }
  // We don't know hot to display this type...
  return lldb::eFormatBytes;
}

static bool ObjCDeclHasIVars(tsuki::ObjCInterfaceDecl *class_interface_decl) {
  while (class_interface_decl) {
    if (class_interface_decl->ivar_size() > 0)
      return true;

    class_interface_decl = class_interface_decl->getSuperClass();
  }
  return false;
}

static std::optional<SymbolFile::ArrayInfo>
GetDynamicArrayInfo(TypeSystemTsuki &ast, SymbolFile *sym_file,
                    tsuki::QualType qual_type,
                    const ExecutionContext *exe_ctx) {
  if (qual_type->isIncompleteArrayType())
    if (std::optional<TsukiASTMetadata> metadata =
            ast.GetMetadata(qual_type.getTypePtr()))
      return sym_file->GetDynamicArrayInfoForUID(metadata->GetUserID(),
                                                 exe_ctx);
  return std::nullopt;
}

llvm::Expected<uint32_t>
TypeSystemTsuki::GetNumChildren(lldb::opaque_compiler_type_t type,
                                bool omit_empty_base_classes,
                                const ExecutionContext *exe_ctx) {
  if (!type)
    return llvm::createStringError("invalid tsuki type");

  uint32_t num_children = 0;
  tsuki::QualType qual_type(RemoveWrappingTypes(GetQualType(type)));
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Builtin:
    switch (llvm::cast<tsuki::BuiltinType>(qual_type)->getKind()) {
    case tsuki::BuiltinType::ObjCId:    // child is Class
    case tsuki::BuiltinType::ObjCClass: // child is Class
      num_children = 1;
      break;

    default:
      break;
    }
    break;

  case tsuki::Type::Complex:
    return 0;
  case tsuki::Type::Record:
    if (GetCompleteQualType(&getASTContext(), qual_type)) {
      const tsuki::RecordType *record_type =
          llvm::cast<tsuki::RecordType>(qual_type.getTypePtr());
      const tsuki::RecordDecl *record_decl =
          record_type->getDecl()->getDefinitionOrSelf();
      const tsuki::CXXRecordDecl *cxx_record_decl =
          llvm::dyn_cast<tsuki::CXXRecordDecl>(record_decl);

      num_children +=
          GetNumBaseClasses(cxx_record_decl, omit_empty_base_classes);
      num_children += std::distance(record_decl->field_begin(),
                               record_decl->field_end());
    } else
      return llvm::createStringError(
          "incomplete type \"" + GetDisplayTypeName(type).GetString() + "\"");
    break;
  case tsuki::Type::ObjCObject:
  case tsuki::Type::ObjCInterface:
    if (GetCompleteQualType(&getASTContext(), qual_type)) {
      const tsuki::ObjCObjectType *objc_class_type =
          llvm::dyn_cast<tsuki::ObjCObjectType>(qual_type.getTypePtr());
      assert(objc_class_type);
      if (objc_class_type) {
        tsuki::ObjCInterfaceDecl *class_interface_decl =
            objc_class_type->getInterface();

        if (class_interface_decl) {

          tsuki::ObjCInterfaceDecl *superclass_interface_decl =
              class_interface_decl->getSuperClass();
          if (superclass_interface_decl) {
            if (omit_empty_base_classes) {
              if (ObjCDeclHasIVars(superclass_interface_decl))
                ++num_children;
            } else
              ++num_children;
          }

          num_children += class_interface_decl->ivar_size();
        }
      }
    }
    break;

  case tsuki::Type::LValueReference:
  case tsuki::Type::RValueReference:
  case tsuki::Type::ObjCObjectPointer: {
    CompilerType pointee_tsuki_type(GetPointeeType(type));

    uint32_t num_pointee_children = 0;
    if (pointee_tsuki_type.IsAggregateType()) {
      auto num_children_or_err =
          pointee_tsuki_type.GetNumChildren(omit_empty_base_classes, exe_ctx);
      if (!num_children_or_err)
        return num_children_or_err;
      num_pointee_children = *num_children_or_err;
    }
    // If this type points to a simple type, then it has 1 child
    if (num_pointee_children == 0)
      num_children = 1;
    else
      num_children = num_pointee_children;
  } break;

  case tsuki::Type::Vector:
  case tsuki::Type::ExtVector:
    num_children =
        llvm::cast<tsuki::VectorType>(qual_type.getTypePtr())->getNumElements();
    break;

  case tsuki::Type::ConstantArray:
    num_children = llvm::cast<tsuki::ConstantArrayType>(qual_type.getTypePtr())
                       ->getSize()
                       .getLimitedValue();
    break;
  case tsuki::Type::IncompleteArray:
    if (auto array_info =
            GetDynamicArrayInfo(*this, GetSymbolFile(), qual_type, exe_ctx))
      // FIXME: Only 1-dimensional arrays are supported.
      num_children = array_info->element_orders.size()
                         ? array_info->element_orders.back().value_or(0)
                         : 0;
    break;

  case tsuki::Type::Pointer: {
    const tsuki::PointerType *pointer_type =
        llvm::cast<tsuki::PointerType>(qual_type.getTypePtr());
    tsuki::QualType pointee_type(pointer_type->getPointeeType());
    CompilerType pointee_tsuki_type(GetType(pointee_type));
    uint32_t num_pointee_children = 0;
    if (pointee_tsuki_type.IsAggregateType()) {
      auto num_children_or_err =
          pointee_tsuki_type.GetNumChildren(omit_empty_base_classes, exe_ctx);
      if (!num_children_or_err)
        return num_children_or_err;
      num_pointee_children = *num_children_or_err;
    }
    if (num_pointee_children == 0) {
      // We have a pointer to a pointee type that claims it has no children. We
      // will want to look at
      num_children = GetNumPointeeChildren(pointee_type);
    } else
      num_children = num_pointee_children;
  } break;

  default:
    break;
  }
  return num_children;
}

CompilerType TypeSystemTsuki::GetBuiltinTypeByName(ConstString name) {
  StringRef name_ref = name.GetStringRef();
  // We compile the regex only the type name fulfills certain
  // necessary conditions. Otherwise we do not bother.
  if (name_ref.consume_front("unsigned _BitInt(") ||
      name_ref.consume_front("_BitInt(")) {
    uint64_t bit_size;
    if (name_ref.consumeInteger(/*Radix=*/10, bit_size))
      return {};

    if (!name_ref.consume_front(")"))
      return {};

    return GetType(getASTContext().getBitIntType(
        name.GetStringRef().starts_with("unsigned"), bit_size));
  }
  return GetBasicType(GetBasicTypeEnumeration(name));
}

lldb::BasicType
TypeSystemTsuki::GetBasicTypeEnumeration(lldb::opaque_compiler_type_t type) {
  if (type) {
    tsuki::QualType qual_type(GetCanonicalQualType(type));
    const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
    if (type_class == tsuki::Type::Builtin) {
      switch (llvm::cast<tsuki::BuiltinType>(qual_type)->getKind()) {
      case tsuki::BuiltinType::Void:
        return eBasicTypeVoid;
      case tsuki::BuiltinType::Bool:
        return eBasicTypeBool;
      case tsuki::BuiltinType::Char_S:
        return eBasicTypeSignedChar;
      case tsuki::BuiltinType::Char_U:
        return eBasicTypeUnsignedChar;
      case tsuki::BuiltinType::Char8:
        return eBasicTypeChar8;
      case tsuki::BuiltinType::Char16:
        return eBasicTypeChar16;
      case tsuki::BuiltinType::Char32:
        return eBasicTypeChar32;
      case tsuki::BuiltinType::UChar:
        return eBasicTypeUnsignedChar;
      case tsuki::BuiltinType::SChar:
        return eBasicTypeSignedChar;
      case tsuki::BuiltinType::WChar_S:
        return eBasicTypeSignedWChar;
      case tsuki::BuiltinType::WChar_U:
        return eBasicTypeUnsignedWChar;
      case tsuki::BuiltinType::Short:
        return eBasicTypeShort;
      case tsuki::BuiltinType::UShort:
        return eBasicTypeUnsignedShort;
      case tsuki::BuiltinType::Int:
        return eBasicTypeInt;
      case tsuki::BuiltinType::UInt:
        return eBasicTypeUnsignedInt;
      case tsuki::BuiltinType::Long:
        return eBasicTypeLong;
      case tsuki::BuiltinType::ULong:
        return eBasicTypeUnsignedLong;
      case tsuki::BuiltinType::LongLong:
        return eBasicTypeLongLong;
      case tsuki::BuiltinType::ULongLong:
        return eBasicTypeUnsignedLongLong;
      case tsuki::BuiltinType::Int128:
        return eBasicTypeInt128;
      case tsuki::BuiltinType::UInt128:
        return eBasicTypeUnsignedInt128;

      case tsuki::BuiltinType::Half:
        return eBasicTypeHalf;
      case tsuki::BuiltinType::Float:
        return eBasicTypeFloat;
      case tsuki::BuiltinType::Double:
        return eBasicTypeDouble;
      case tsuki::BuiltinType::LongDouble:
        return eBasicTypeLongDouble;
      case tsuki::BuiltinType::Float128:
        return eBasicTypeFloat128;

      case tsuki::BuiltinType::NullPtr:
        return eBasicTypeNullPtr;
      case tsuki::BuiltinType::ObjCId:
        return eBasicTypeObjCID;
      case tsuki::BuiltinType::ObjCClass:
        return eBasicTypeObjCClass;
      case tsuki::BuiltinType::ObjCSel:
        return eBasicTypeObjCSel;
      default:
        return eBasicTypeOther;
      }
    }
  }
  return eBasicTypeInvalid;
}

void TypeSystemTsuki::ForEachEnumerator(
    lldb::opaque_compiler_type_t type,
    std::function<bool(const CompilerType &integer_type,
                       ConstString name,
                       const llvm::APSInt &value)> const &callback) {
  const tsuki::EnumType *enum_type =
      llvm::dyn_cast<tsuki::EnumType>(GetCanonicalQualType(type));
  if (enum_type) {
    const tsuki::EnumDecl *enum_decl =
        enum_type->getDecl()->getDefinitionOrSelf();
    if (enum_decl) {
      CompilerType integer_type = GetType(enum_decl->getIntegerType());

      tsuki::EnumDecl::enumerator_iterator enum_pos, enum_end_pos;
      for (enum_pos = enum_decl->enumerator_begin(),
          enum_end_pos = enum_decl->enumerator_end();
           enum_pos != enum_end_pos; ++enum_pos) {
        ConstString name(enum_pos->getNameAsString());
        if (!callback(integer_type, name, enum_pos->getInitVal()))
          break;
      }
    }
  }
}

#pragma mark Aggregate Types

uint32_t TypeSystemTsuki::GetNumFields(lldb::opaque_compiler_type_t type) {
  if (!type)
    return 0;

  uint32_t count = 0;
  tsuki::QualType qual_type(RemoveWrappingTypes(GetCanonicalQualType(type)));
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Record:
    if (GetCompleteType(type)) {
      const tsuki::RecordType *record_type =
          llvm::dyn_cast<tsuki::RecordType>(qual_type.getTypePtr());
      if (record_type) {
        tsuki::RecordDecl *record_decl =
            record_type->getDecl()->getDefinition();
        if (record_decl) {
          count = std::distance(record_decl->field_begin(),
                                record_decl->field_end());
        }
      }
    }
    break;

  case tsuki::Type::ObjCObjectPointer: {
    const tsuki::ObjCObjectPointerType *objc_class_type =
        qual_type->castAs<tsuki::ObjCObjectPointerType>();
    const tsuki::ObjCInterfaceType *objc_interface_type =
        objc_class_type->getInterfaceType();
    if (objc_interface_type &&
        GetCompleteType(static_cast<lldb::opaque_compiler_type_t>(
            const_cast<tsuki::ObjCInterfaceType *>(objc_interface_type)))) {
      tsuki::ObjCInterfaceDecl *class_interface_decl =
          objc_interface_type->getDecl();
      if (class_interface_decl) {
        count = class_interface_decl->ivar_size();
      }
    }
    break;
  }

  case tsuki::Type::ObjCObject:
  case tsuki::Type::ObjCInterface:
    if (GetCompleteType(type)) {
      const tsuki::ObjCObjectType *objc_class_type =
          llvm::dyn_cast<tsuki::ObjCObjectType>(qual_type.getTypePtr());
      if (objc_class_type) {
        tsuki::ObjCInterfaceDecl *class_interface_decl =
            objc_class_type->getInterface();

        if (class_interface_decl)
          count = class_interface_decl->ivar_size();
      }
    }
    break;

  default:
    break;
  }
  return count;
}

static lldb::opaque_compiler_type_t
GetObjCFieldAtIndex(tsuki::ASTContext *ast,
                    tsuki::ObjCInterfaceDecl *class_interface_decl, size_t idx,
                    std::string &name, uint64_t *bit_offset_ptr,
                    uint32_t *bitfield_bit_size_ptr, bool *is_bitfield_ptr) {
  if (class_interface_decl) {
    if (idx < (class_interface_decl->ivar_size())) {
      tsuki::ObjCInterfaceDecl::ivar_iterator ivar_pos,
          ivar_end = class_interface_decl->ivar_end();
      uint32_t ivar_idx = 0;

      for (ivar_pos = class_interface_decl->ivar_begin(); ivar_pos != ivar_end;
           ++ivar_pos, ++ivar_idx) {
        if (ivar_idx == idx) {
          const tsuki::ObjCIvarDecl *ivar_decl = *ivar_pos;

          tsuki::QualType ivar_qual_type(ivar_decl->getType());

          name.assign(ivar_decl->getNameAsString());

          if (bit_offset_ptr) {
            const tsuki::ASTRecordLayout &interface_layout =
                ast->getASTObjCInterfaceLayout(class_interface_decl);
            *bit_offset_ptr = interface_layout.getFieldOffset(ivar_idx);
          }

          const bool is_bitfield = ivar_pos->isBitField();

          if (bitfield_bit_size_ptr) {
            *bitfield_bit_size_ptr = 0;

            if (is_bitfield && ast) {
              tsuki::Expr *bitfield_bit_size_expr = ivar_pos->getBitWidth();
              tsuki::Expr::EvalResult result;
              if (bitfield_bit_size_expr &&
                  bitfield_bit_size_expr->EvaluateAsInt(result, *ast)) {
                llvm::APSInt bitfield_apsint = result.Val.getInt();
                *bitfield_bit_size_ptr = bitfield_apsint.getLimitedValue();
              }
            }
          }
          if (is_bitfield_ptr)
            *is_bitfield_ptr = is_bitfield;

          return ivar_qual_type.getAsOpaquePtr();
        }
      }
    }
  }
  return nullptr;
}

CompilerType TypeSystemTsuki::GetFieldAtIndex(lldb::opaque_compiler_type_t type,
                                              size_t idx, std::string &name,
                                              uint64_t *bit_offset_ptr,
                                              uint32_t *bitfield_bit_size_ptr,
                                              bool *is_bitfield_ptr) {
  if (!type)
    return CompilerType();

  tsuki::QualType qual_type(RemoveWrappingTypes(GetCanonicalQualType(type)));
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Record:
    if (GetCompleteType(type)) {
      const tsuki::RecordType *record_type =
          llvm::cast<tsuki::RecordType>(qual_type.getTypePtr());
      const tsuki::RecordDecl *record_decl =
          record_type->getDecl()->getDefinitionOrSelf();
      uint32_t field_idx = 0;
      tsuki::RecordDecl::field_iterator field, field_end;
      for (field = record_decl->field_begin(),
          field_end = record_decl->field_end();
           field != field_end; ++field, ++field_idx) {
        if (idx == field_idx) {
          // Print the member type if requested
          // Print the member name and equal sign
          name.assign(field->getNameAsString());

          // Figure out the type byte size (field_type_info.first) and
          // alignment (field_type_info.second) from the AST context.
          if (bit_offset_ptr) {
            const tsuki::ASTRecordLayout &record_layout =
                getASTContext().getASTRecordLayout(record_decl);
            *bit_offset_ptr = record_layout.getFieldOffset(field_idx);
          }

          const bool is_bitfield = field->isBitField();

          if (bitfield_bit_size_ptr) {
            *bitfield_bit_size_ptr = 0;

            if (is_bitfield) {
              tsuki::Expr *bitfield_bit_size_expr = field->getBitWidth();
              tsuki::Expr::EvalResult result;
              if (bitfield_bit_size_expr &&
                  bitfield_bit_size_expr->EvaluateAsInt(result,
                                                        getASTContext())) {
                llvm::APSInt bitfield_apsint = result.Val.getInt();
                *bitfield_bit_size_ptr = bitfield_apsint.getLimitedValue();
              }
            }
          }
          if (is_bitfield_ptr)
            *is_bitfield_ptr = is_bitfield;

          return GetType(field->getType());
        }
      }
    }
    break;

  case tsuki::Type::ObjCObjectPointer: {
    const tsuki::ObjCObjectPointerType *objc_class_type =
        qual_type->castAs<tsuki::ObjCObjectPointerType>();
    const tsuki::ObjCInterfaceType *objc_interface_type =
        objc_class_type->getInterfaceType();
    if (objc_interface_type &&
        GetCompleteType(static_cast<lldb::opaque_compiler_type_t>(
            const_cast<tsuki::ObjCInterfaceType *>(objc_interface_type)))) {
      tsuki::ObjCInterfaceDecl *class_interface_decl =
          objc_interface_type->getDecl();
      if (class_interface_decl) {
        return CompilerType(
            weak_from_this(),
            GetObjCFieldAtIndex(&getASTContext(), class_interface_decl, idx,
                                name, bit_offset_ptr, bitfield_bit_size_ptr,
                                is_bitfield_ptr));
      }
    }
    break;
  }

  case tsuki::Type::ObjCObject:
  case tsuki::Type::ObjCInterface:
    if (GetCompleteType(type)) {
      const tsuki::ObjCObjectType *objc_class_type =
          llvm::dyn_cast<tsuki::ObjCObjectType>(qual_type.getTypePtr());
      assert(objc_class_type);
      if (objc_class_type) {
        tsuki::ObjCInterfaceDecl *class_interface_decl =
            objc_class_type->getInterface();
        return CompilerType(
            weak_from_this(),
            GetObjCFieldAtIndex(&getASTContext(), class_interface_decl, idx,
                                name, bit_offset_ptr, bitfield_bit_size_ptr,
                                is_bitfield_ptr));
      }
    }
    break;

  default:
    break;
  }
  return CompilerType();
}

uint32_t
TypeSystemTsuki::GetNumDirectBaseClasses(lldb::opaque_compiler_type_t type) {
  uint32_t count = 0;
  tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Record:
    if (GetCompleteType(type)) {
      const tsuki::CXXRecordDecl *cxx_record_decl =
          qual_type->getAsCXXRecordDecl();
      if (cxx_record_decl)
        count = cxx_record_decl->getNumBases();
    }
    break;

  case tsuki::Type::ObjCObjectPointer:
    count = GetPointeeType(type).GetNumDirectBaseClasses();
    break;

  case tsuki::Type::ObjCObject:
    if (GetCompleteType(type)) {
      const tsuki::ObjCObjectType *objc_class_type =
          qual_type->getAsObjCQualifiedInterfaceType();
      if (objc_class_type) {
        tsuki::ObjCInterfaceDecl *class_interface_decl =
            objc_class_type->getInterface();

        if (class_interface_decl && class_interface_decl->getSuperClass())
          count = 1;
      }
    }
    break;
  case tsuki::Type::ObjCInterface:
    if (GetCompleteType(type)) {
      const tsuki::ObjCInterfaceType *objc_interface_type =
          qual_type->getAs<tsuki::ObjCInterfaceType>();
      if (objc_interface_type) {
        tsuki::ObjCInterfaceDecl *class_interface_decl =
            objc_interface_type->getInterface();

        if (class_interface_decl && class_interface_decl->getSuperClass())
          count = 1;
      }
    }
    break;

  default:
    break;
  }
  return count;
}

uint32_t
TypeSystemTsuki::GetNumVirtualBaseClasses(lldb::opaque_compiler_type_t type) {
  uint32_t count = 0;
  tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Record:
    if (GetCompleteType(type)) {
      const tsuki::CXXRecordDecl *cxx_record_decl =
          qual_type->getAsCXXRecordDecl();
      if (cxx_record_decl)
        count = cxx_record_decl->getNumVBases();
    }
    break;

  default:
    break;
  }
  return count;
}

CompilerType TypeSystemTsuki::GetDirectBaseClassAtIndex(
    lldb::opaque_compiler_type_t type, size_t idx, uint32_t *bit_offset_ptr) {
  tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Record:
    if (GetCompleteType(type)) {
      const tsuki::CXXRecordDecl *cxx_record_decl =
          qual_type->getAsCXXRecordDecl();
      if (cxx_record_decl) {
        uint32_t curr_idx = 0;
        tsuki::CXXRecordDecl::base_class_const_iterator base_class,
            base_class_end;
        for (base_class = cxx_record_decl->bases_begin(),
            base_class_end = cxx_record_decl->bases_end();
             base_class != base_class_end; ++base_class, ++curr_idx) {
          if (curr_idx == idx) {
            if (bit_offset_ptr) {
              const tsuki::ASTRecordLayout &record_layout =
                  getASTContext().getASTRecordLayout(cxx_record_decl);
              const tsuki::CXXRecordDecl *base_class_decl =
                  llvm::cast<tsuki::CXXRecordDecl>(
                      base_class->getType()
                          ->castAs<tsuki::RecordType>()
                          ->getDecl());
              if (base_class->isVirtual())
                *bit_offset_ptr =
                    record_layout.getVBaseClassOffset(base_class_decl)
                        .getQuantity() *
                    8;
              else
                *bit_offset_ptr =
                    record_layout.getBaseClassOffset(base_class_decl)
                        .getQuantity() *
                    8;
            }
            return GetType(base_class->getType());
          }
        }
      }
    }
    break;

  case tsuki::Type::ObjCObjectPointer:
    return GetPointeeType(type).GetDirectBaseClassAtIndex(idx, bit_offset_ptr);

  case tsuki::Type::ObjCObject:
    if (idx == 0 && GetCompleteType(type)) {
      const tsuki::ObjCObjectType *objc_class_type =
          qual_type->getAsObjCQualifiedInterfaceType();
      if (objc_class_type) {
        tsuki::ObjCInterfaceDecl *class_interface_decl =
            objc_class_type->getInterface();

        if (class_interface_decl) {
          tsuki::ObjCInterfaceDecl *superclass_interface_decl =
              class_interface_decl->getSuperClass();
          if (superclass_interface_decl) {
            if (bit_offset_ptr)
              *bit_offset_ptr = 0;
            return GetType(getASTContext().getObjCInterfaceType(
                superclass_interface_decl));
          }
        }
      }
    }
    break;
  case tsuki::Type::ObjCInterface:
    if (idx == 0 && GetCompleteType(type)) {
      const tsuki::ObjCObjectType *objc_interface_type =
          qual_type->getAs<tsuki::ObjCInterfaceType>();
      if (objc_interface_type) {
        tsuki::ObjCInterfaceDecl *class_interface_decl =
            objc_interface_type->getInterface();

        if (class_interface_decl) {
          tsuki::ObjCInterfaceDecl *superclass_interface_decl =
              class_interface_decl->getSuperClass();
          if (superclass_interface_decl) {
            if (bit_offset_ptr)
              *bit_offset_ptr = 0;
            return GetType(getASTContext().getObjCInterfaceType(
                superclass_interface_decl));
          }
        }
      }
    }
    break;

  default:
    break;
  }
  return CompilerType();
}

CompilerType TypeSystemTsuki::GetVirtualBaseClassAtIndex(
    lldb::opaque_compiler_type_t type, size_t idx, uint32_t *bit_offset_ptr) {
  tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Record:
    if (GetCompleteType(type)) {
      const tsuki::CXXRecordDecl *cxx_record_decl =
          qual_type->getAsCXXRecordDecl();
      if (cxx_record_decl) {
        uint32_t curr_idx = 0;
        tsuki::CXXRecordDecl::base_class_const_iterator base_class,
            base_class_end;
        for (base_class = cxx_record_decl->vbases_begin(),
            base_class_end = cxx_record_decl->vbases_end();
             base_class != base_class_end; ++base_class, ++curr_idx) {
          if (curr_idx == idx) {
            if (bit_offset_ptr) {
              const tsuki::ASTRecordLayout &record_layout =
                  getASTContext().getASTRecordLayout(cxx_record_decl);
              const tsuki::CXXRecordDecl *base_class_decl =
                  llvm::cast<tsuki::CXXRecordDecl>(
                      base_class->getType()
                          ->castAs<tsuki::RecordType>()
                          ->getDecl());
              *bit_offset_ptr =
                  record_layout.getVBaseClassOffset(base_class_decl)
                      .getQuantity() *
                  8;
            }
            return GetType(base_class->getType());
          }
        }
      }
    }
    break;

  default:
    break;
  }
  return CompilerType();
}

CompilerDecl
TypeSystemTsuki::GetStaticFieldWithName(lldb::opaque_compiler_type_t type,
                                        llvm::StringRef name) {
  tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));
  switch (qual_type->getTypeClass()) {
  case tsuki::Type::Record: {
    if (!GetCompleteType(type))
      return CompilerDecl();

    const tsuki::RecordType *record_type =
        llvm::cast<tsuki::RecordType>(qual_type.getTypePtr());
    const tsuki::RecordDecl *record_decl =
        record_type->getDecl()->getDefinitionOrSelf();

    tsuki::DeclarationName decl_name(&getASTContext().Idents.get(name));
    for (NamedDecl *decl : record_decl->lookup(decl_name)) {
      auto *var_decl = dyn_cast<tsuki::VarDecl>(decl);
      if (!var_decl || var_decl->getStorageClass() != tsuki::SC_Static)
        continue;

      return CompilerDecl(this, var_decl);
    }
    break;
  }

  default:
    break;
  }
  return CompilerDecl();
}

// If a pointer to a pointee type (the tsuki_type arg) says that it has no
// children, then we either need to trust it, or override it and return a
// different result. For example, an "int *" has one child that is an integer,
// but a function pointer doesn't have any children. Likewise if a Record type
// claims it has no children, then there really is nothing to show.
uint32_t TypeSystemTsuki::GetNumPointeeChildren(tsuki::QualType type) {
  if (type.isNull())
    return 0;

  tsuki::QualType qual_type = RemoveWrappingTypes(type.getCanonicalType());
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Builtin:
    switch (llvm::cast<tsuki::BuiltinType>(qual_type)->getKind()) {
    case tsuki::BuiltinType::UnknownAny:
    case tsuki::BuiltinType::Void:
    case tsuki::BuiltinType::NullPtr:
    case tsuki::BuiltinType::OCLEvent:
    case tsuki::BuiltinType::OCLImage1dRO:
    case tsuki::BuiltinType::OCLImage1dWO:
    case tsuki::BuiltinType::OCLImage1dRW:
    case tsuki::BuiltinType::OCLImage1dArrayRO:
    case tsuki::BuiltinType::OCLImage1dArrayWO:
    case tsuki::BuiltinType::OCLImage1dArrayRW:
    case tsuki::BuiltinType::OCLImage1dBufferRO:
    case tsuki::BuiltinType::OCLImage1dBufferWO:
    case tsuki::BuiltinType::OCLImage1dBufferRW:
    case tsuki::BuiltinType::OCLImage2dRO:
    case tsuki::BuiltinType::OCLImage2dWO:
    case tsuki::BuiltinType::OCLImage2dRW:
    case tsuki::BuiltinType::OCLImage2dArrayRO:
    case tsuki::BuiltinType::OCLImage2dArrayWO:
    case tsuki::BuiltinType::OCLImage2dArrayRW:
    case tsuki::BuiltinType::OCLImage3dRO:
    case tsuki::BuiltinType::OCLImage3dWO:
    case tsuki::BuiltinType::OCLImage3dRW:
    case tsuki::BuiltinType::OCLSampler:
    case tsuki::BuiltinType::HLSLResource:
      return 0;
    case tsuki::BuiltinType::Bool:
    case tsuki::BuiltinType::Char_U:
    case tsuki::BuiltinType::UChar:
    case tsuki::BuiltinType::WChar_U:
    case tsuki::BuiltinType::Char16:
    case tsuki::BuiltinType::Char32:
    case tsuki::BuiltinType::UShort:
    case tsuki::BuiltinType::UInt:
    case tsuki::BuiltinType::ULong:
    case tsuki::BuiltinType::ULongLong:
    case tsuki::BuiltinType::UInt128:
    case tsuki::BuiltinType::Char_S:
    case tsuki::BuiltinType::SChar:
    case tsuki::BuiltinType::WChar_S:
    case tsuki::BuiltinType::Short:
    case tsuki::BuiltinType::Int:
    case tsuki::BuiltinType::Long:
    case tsuki::BuiltinType::LongLong:
    case tsuki::BuiltinType::Int128:
    case tsuki::BuiltinType::Float:
    case tsuki::BuiltinType::Double:
    case tsuki::BuiltinType::LongDouble:
    case tsuki::BuiltinType::Float128:
    case tsuki::BuiltinType::Dependent:
    case tsuki::BuiltinType::Overload:
    case tsuki::BuiltinType::ObjCId:
    case tsuki::BuiltinType::ObjCClass:
    case tsuki::BuiltinType::ObjCSel:
    case tsuki::BuiltinType::BoundMember:
    case tsuki::BuiltinType::Half:
    case tsuki::BuiltinType::ARCUnbridgedCast:
    case tsuki::BuiltinType::PseudoObject:
    case tsuki::BuiltinType::BuiltinFn:
    case tsuki::BuiltinType::ArraySection:
      return 1;
    default:
      return 0;
    }
    break;

  case tsuki::Type::Complex:
    return 1;
  case tsuki::Type::Pointer:
    return 1;
  case tsuki::Type::BlockPointer:
    return 0; // If block pointers don't have debug info, then no children for
              // them
  case tsuki::Type::LValueReference:
    return 1;
  case tsuki::Type::RValueReference:
    return 1;
  case tsuki::Type::MemberPointer:
    return 0;
  case tsuki::Type::ConstantArray:
    return 0;
  case tsuki::Type::IncompleteArray:
    return 0;
  case tsuki::Type::VariableArray:
    return 0;
  case tsuki::Type::DependentSizedArray:
    return 0;
  case tsuki::Type::DependentSizedExtVector:
    return 0;
  case tsuki::Type::Vector:
    return 0;
  case tsuki::Type::ExtVector:
    return 0;
  case tsuki::Type::FunctionProto:
    return 0; // When we function pointers, they have no children...
  case tsuki::Type::FunctionNoProto:
    return 0; // When we function pointers, they have no children...
  case tsuki::Type::UnresolvedUsing:
    return 0;
  case tsuki::Type::Record:
    return 0;
  case tsuki::Type::Enum:
    return 1;
  case tsuki::Type::TemplateTypeParm:
    return 1;
  case tsuki::Type::SubstTemplateTypeParm:
    return 1;
  case tsuki::Type::TemplateSpecialization:
    return 1;
  case tsuki::Type::InjectedClassName:
    return 0;
  case tsuki::Type::DependentName:
    return 1;
  case tsuki::Type::ObjCObject:
    return 0;
  case tsuki::Type::ObjCInterface:
    return 0;
  case tsuki::Type::ObjCObjectPointer:
    return 1;
  default:
    break;
  }
  return 0;
}

llvm::Expected<CompilerType> TypeSystemTsuki::GetDereferencedType(
    lldb::opaque_compiler_type_t type, ExecutionContext *exe_ctx,
    std::string &deref_name, uint32_t &deref_byte_size,
    int32_t &deref_byte_offset, ValueObject *valobj, uint64_t &language_flags) {
  bool type_valid = IsPointerOrReferenceType(type, nullptr) ||
                    IsArrayType(type, nullptr, nullptr, nullptr);
  if (!type_valid)
    return llvm::createStringError("not a pointer, reference or array type");
  uint32_t child_bitfield_bit_size = 0;
  uint32_t child_bitfield_bit_offset = 0;
  bool child_is_base_class;
  bool child_is_deref_of_parent;
  return GetChildCompilerTypeAtIndex(
      type, exe_ctx, 0, false, true, false, deref_name, deref_byte_size,
      deref_byte_offset, child_bitfield_bit_size, child_bitfield_bit_offset,
      child_is_base_class, child_is_deref_of_parent, valobj, language_flags);
}

llvm::Expected<CompilerType> TypeSystemTsuki::GetChildCompilerTypeAtIndex(
    lldb::opaque_compiler_type_t type, ExecutionContext *exe_ctx, size_t idx,
    bool transparent_pointers, bool omit_empty_base_classes,
    bool ignore_array_bounds, std::string &child_name,
    uint32_t &child_byte_size, int32_t &child_byte_offset,
    uint32_t &child_bitfield_bit_size, uint32_t &child_bitfield_bit_offset,
    bool &child_is_base_class, bool &child_is_deref_of_parent,
    ValueObject *valobj, uint64_t &language_flags) {
  if (!type)
    return llvm::createStringError("invalid type");

  auto get_exe_scope = [&exe_ctx]() {
    return exe_ctx ? exe_ctx->GetBestExecutionContextScope() : nullptr;
  };

  tsuki::QualType parent_qual_type(
      RemoveWrappingTypes(GetCanonicalQualType(type)));
  const tsuki::Type::TypeClass parent_type_class =
      parent_qual_type->getTypeClass();
  child_bitfield_bit_size = 0;
  child_bitfield_bit_offset = 0;
  child_is_base_class = false;
  language_flags = 0;

  auto num_children_or_err =
      GetNumChildren(type, omit_empty_base_classes, exe_ctx);
  if (!num_children_or_err)
    return num_children_or_err.takeError();

  const bool idx_is_valid = idx < *num_children_or_err;
  int32_t bit_offset;
  switch (parent_type_class) {
  case tsuki::Type::Builtin:
    if (!idx_is_valid)
      return llvm::createStringError("invalid index");

    switch (llvm::cast<tsuki::BuiltinType>(parent_qual_type)->getKind()) {
    case tsuki::BuiltinType::ObjCId:
    case tsuki::BuiltinType::ObjCClass:
      child_name = "isa";
      child_byte_size =
          getASTContext().getTypeSize(getASTContext().ObjCBuiltinClassTy) /
          CHAR_BIT;
      return GetType(getASTContext().ObjCBuiltinClassTy);

    default:
      break;
    }
    break;
  case tsuki::Type::Record: {
    if (!idx_is_valid)
      return llvm::createStringError("invalid index");
    if (!GetCompleteType(type))
      return llvm::createStringError("cannot complete type");

    const tsuki::RecordType *record_type =
        llvm::cast<tsuki::RecordType>(parent_qual_type.getTypePtr());
    const tsuki::RecordDecl *record_decl =
        record_type->getDecl()->getDefinitionOrSelf();
    const tsuki::ASTRecordLayout &record_layout =
        getASTContext().getASTRecordLayout(record_decl);
    uint32_t child_idx = 0;

    const tsuki::CXXRecordDecl *cxx_record_decl =
        llvm::dyn_cast<tsuki::CXXRecordDecl>(record_decl);
    if (cxx_record_decl) {
      // We might have base classes to print out first
      tsuki::CXXRecordDecl::base_class_const_iterator base_class,
          base_class_end;
      for (base_class = cxx_record_decl->bases_begin(),
          base_class_end = cxx_record_decl->bases_end();
           base_class != base_class_end; ++base_class) {
        const tsuki::CXXRecordDecl *base_class_decl = nullptr;

        // Skip empty base classes
        if (omit_empty_base_classes) {
          base_class_decl =
              llvm::cast<tsuki::CXXRecordDecl>(
                  base_class->getType()->getAs<tsuki::RecordType>()->getDecl())
                  ->getDefinitionOrSelf();
          if (!TypeSystemTsuki::RecordHasFields(base_class_decl))
            continue;
        }

        if (idx == child_idx) {
          if (base_class_decl == nullptr)
            base_class_decl = llvm::cast<tsuki::CXXRecordDecl>(
                                  base_class->getType()
                                      ->getAs<tsuki::RecordType>()
                                      ->getDecl())
                                  ->getDefinitionOrSelf();

          if (base_class->isVirtual()) {
            bool handled = false;
            if (valobj) {
              tsuki::VTableContextBase *vtable_ctx =
                  getASTContext().getVTableContext();
              if (vtable_ctx)
                handled = GetVBaseBitOffset(*vtable_ctx, *valobj, record_layout,
                                            cxx_record_decl, base_class_decl,
                                            bit_offset);
            }
            if (!handled)
              bit_offset = record_layout.getVBaseClassOffset(base_class_decl)
                               .getQuantity() *
                           8;
          } else
            bit_offset = record_layout.getBaseClassOffset(base_class_decl)
                             .getQuantity() *
                         8;

          // Base classes should be a multiple of 8 bits in size
          child_byte_offset = bit_offset / 8;
          CompilerType base_class_tsuki_type = GetType(base_class->getType());
          child_name = base_class_tsuki_type.GetTypeName().AsCString("");
          auto size_or_err = base_class_tsuki_type.GetBitSize(get_exe_scope());
          if (!size_or_err)
            return llvm::joinErrors(
                llvm::createStringError("no size info for base class"),
                size_or_err.takeError());

          uint64_t base_class_tsuki_type_bit_size = *size_or_err;

          // Base classes bit sizes should be a multiple of 8 bits in size
          assert(base_class_tsuki_type_bit_size % 8 == 0);
          child_byte_size = base_class_tsuki_type_bit_size / 8;
          child_is_base_class = true;
          return base_class_tsuki_type;
        }
        // We don't increment the child index in the for loop since we might
        // be skipping empty base classes
        ++child_idx;
      }
    }
    // Make sure index is in range...
    uint32_t field_idx = 0;
    tsuki::RecordDecl::field_iterator field, field_end;
    for (field = record_decl->field_begin(),
        field_end = record_decl->field_end();
         field != field_end; ++field, ++field_idx, ++child_idx) {
      if (idx == child_idx) {
        // Print the member type if requested
        // Print the member name and equal sign
        child_name.assign(field->getNameAsString());

        // Figure out the type byte size (field_type_info.first) and
        // alignment (field_type_info.second) from the AST context.
        CompilerType field_tsuki_type = GetType(field->getType());
        assert(field_idx < record_layout.getFieldCount());
        auto size_or_err = field_tsuki_type.GetByteSize(get_exe_scope());
        if (!size_or_err)
          return llvm::joinErrors(
              llvm::createStringError("no size info for field"),
              size_or_err.takeError());

        child_byte_size = *size_or_err;
        const uint32_t child_bit_size = child_byte_size * 8;

        // Figure out the field offset within the current struct/union/class
        // type
        bit_offset = record_layout.getFieldOffset(field_idx);
        if (FieldIsBitfield(*field, child_bitfield_bit_size)) {
          child_bitfield_bit_offset = bit_offset % child_bit_size;
          const uint32_t child_bit_offset =
              bit_offset - child_bitfield_bit_offset;
          child_byte_offset = child_bit_offset / 8;
        } else {
          child_byte_offset = bit_offset / 8;
        }

        return field_tsuki_type;
      }
    }
  } break;
  case tsuki::Type::ObjCObject:
  case tsuki::Type::ObjCInterface: {
    if (!idx_is_valid)
      return llvm::createStringError("invalid index");
    if (!GetCompleteType(type))
      return llvm::createStringError("cannot complete type");

    const tsuki::ObjCObjectType *objc_class_type =
        llvm::dyn_cast<tsuki::ObjCObjectType>(parent_qual_type.getTypePtr());
    assert(objc_class_type);
    if (!objc_class_type)
      return llvm::createStringError("unexpected object type");

    uint32_t child_idx = 0;
    tsuki::ObjCInterfaceDecl *class_interface_decl =
        objc_class_type->getInterface();

    if (!class_interface_decl)
      return llvm::createStringError("cannot get interface decl");

    const tsuki::ASTRecordLayout &interface_layout =
        getASTContext().getASTObjCInterfaceLayout(class_interface_decl);
    tsuki::ObjCInterfaceDecl *superclass_interface_decl =
        class_interface_decl->getSuperClass();
    if (superclass_interface_decl) {
      if (omit_empty_base_classes) {
        CompilerType base_class_tsuki_type = GetType(
            getASTContext().getObjCInterfaceType(superclass_interface_decl));
        if (llvm::expectedToOptional(base_class_tsuki_type.GetNumChildren(
                                         omit_empty_base_classes, exe_ctx))
                .value_or(0) > 0) {
          if (idx == 0) {
            tsuki::QualType ivar_qual_type(getASTContext().getObjCInterfaceType(
                superclass_interface_decl));

            child_name.assign(superclass_interface_decl->getNameAsString());

            tsuki::TypeInfo ivar_type_info =
                getASTContext().getTypeInfo(ivar_qual_type.getTypePtr());

            child_byte_size = ivar_type_info.Width / 8;
            child_byte_offset = 0;
            child_is_base_class = true;

            return GetType(ivar_qual_type);
          }

          ++child_idx;
        }
      } else
        ++child_idx;
    }

    const uint32_t superclass_idx = child_idx;

    if (idx < (child_idx + class_interface_decl->ivar_size())) {
      tsuki::ObjCInterfaceDecl::ivar_iterator ivar_pos,
          ivar_end = class_interface_decl->ivar_end();

      for (ivar_pos = class_interface_decl->ivar_begin(); ivar_pos != ivar_end;
           ++ivar_pos) {
        if (child_idx == idx) {
          tsuki::ObjCIvarDecl *ivar_decl = *ivar_pos;

          tsuki::QualType ivar_qual_type(ivar_decl->getType());

          child_name.assign(ivar_decl->getNameAsString());

          tsuki::TypeInfo ivar_type_info =
              getASTContext().getTypeInfo(ivar_qual_type.getTypePtr());

          child_byte_size = ivar_type_info.Width / 8;

          // Figure out the field offset within the current
          // struct/union/class type For ObjC objects, we can't trust the
          // bit offset we get from the Tsuki AST, since that doesn't
          // account for the space taken up by unbacked properties, or
          // from the changing size of base classes that are newer than
          // this class. So if we have a process around that we can ask
          // about this object, do so.
          child_byte_offset = LLDB_INVALID_IVAR_OFFSET;
          Process *process = nullptr;
          if (exe_ctx)
            process = exe_ctx->GetProcessPtr();
          if (process) {
            ObjTSukiuageRuntime *objc_runtime =
                ObjTSukiuageRuntime::Get(*process);
            if (objc_runtime != nullptr) {
              CompilerType parent_ast_type = GetType(parent_qual_type);
              child_byte_offset = objc_runtime->GetByteOffsetForIvar(
                  parent_ast_type, ivar_decl->getNameAsString().c_str());
            }
          }

          // Setting this to INT32_MAX to make sure we don't compute it
          // twice...
          bit_offset = INT32_MAX;

          if (child_byte_offset ==
              static_cast<int32_t>(LLDB_INVALID_IVAR_OFFSET)) {
            bit_offset =
                interface_layout.getFieldOffset(child_idx - superclass_idx);
            child_byte_offset = bit_offset / 8;
          }

          // Note, the ObjC Ivar Byte offset is just that, it doesn't
          // account for the bit offset of a bitfield within its
          // containing object.  So regardless of where we get the byte
          // offset from, we still need to get the bit offset for
          // bitfields from the layout.

          if (FieldIsBitfield(ivar_decl, child_bitfield_bit_size)) {
            if (bit_offset == INT32_MAX)
              bit_offset =
                  interface_layout.getFieldOffset(child_idx - superclass_idx);

            child_bitfield_bit_offset = bit_offset % 8;
          }
          return GetType(ivar_qual_type);
        }
        ++child_idx;
      }
    }
  } break;

  case tsuki::Type::ObjCObjectPointer: {
    if (!idx_is_valid)
      return llvm::createStringError("invalid index");
    CompilerType pointee_tsuki_type(GetPointeeType(type));

    if (transparent_pointers && pointee_tsuki_type.IsAggregateType()) {
      child_is_deref_of_parent = false;
      bool tmp_child_is_deref_of_parent = false;
      return pointee_tsuki_type.GetChildCompilerTypeAtIndex(
          exe_ctx, idx, transparent_pointers, omit_empty_base_classes,
          ignore_array_bounds, child_name, child_byte_size, child_byte_offset,
          child_bitfield_bit_size, child_bitfield_bit_offset,
          child_is_base_class, tmp_child_is_deref_of_parent, valobj,
          language_flags);
    } else {
      child_is_deref_of_parent = true;
      const char *parent_name =
          valobj ? valobj->GetName().GetCString() : nullptr;
      if (parent_name) {
        child_name.assign(1, '*');
        child_name += parent_name;
      }

      // We have a pointer to an simple type
      if (idx == 0 && pointee_tsuki_type.GetCompleteType()) {
        auto size_or_err = pointee_tsuki_type.GetByteSize(get_exe_scope());
        if (!size_or_err)
          return size_or_err.takeError();
        child_byte_size = *size_or_err;
        child_byte_offset = 0;
        return pointee_tsuki_type;
      }
    }
  } break;

  case tsuki::Type::Vector:
  case tsuki::Type::ExtVector: {
    if (!idx_is_valid)
      return llvm::createStringError("invalid index");
    const tsuki::VectorType *array =
        llvm::cast<tsuki::VectorType>(parent_qual_type.getTypePtr());
    if (!array)
      return llvm::createStringError("unexpected vector type");

    CompilerType element_type = GetType(array->getElementType());
    if (!element_type.GetCompleteType())
      return llvm::createStringError("cannot complete type");

    char element_name[64];
    ::snprintf(element_name, sizeof(element_name), "[%" PRIu64 "]",
               static_cast<uint64_t>(idx));
    child_name.assign(element_name);
    auto size_or_err = element_type.GetByteSize(get_exe_scope());
    if (!size_or_err)
      return size_or_err.takeError();
    child_byte_size = *size_or_err;
    child_byte_offset = (int32_t)idx * (int32_t)child_byte_size;
    return element_type;
  }
  case tsuki::Type::ConstantArray:
  case tsuki::Type::IncompleteArray: {
    if (!ignore_array_bounds && !idx_is_valid)
      return llvm::createStringError("invalid index");
    const tsuki::ArrayType *array = GetQualType(type)->getAsArrayTypeUnsafe();
    if (!array)
      return llvm::createStringError("unexpected array type");
    CompilerType element_type = GetType(array->getElementType());
    if (!element_type.GetCompleteType())
      return llvm::createStringError("cannot complete type");

    child_name = std::string(llvm::formatv("[{0}]", idx));
    auto size_or_err = element_type.GetByteSize(get_exe_scope());
    if (!size_or_err)
      return size_or_err.takeError();
    child_byte_size = *size_or_err;
    child_byte_offset = (int32_t)idx * (int32_t)child_byte_size;
    return element_type;
  }
  case tsuki::Type::Pointer: {
    CompilerType pointee_tsuki_type(GetPointeeType(type));

    // Don't dereference "void *" pointers
    if (pointee_tsuki_type.IsVoidType())
      return llvm::createStringError("cannot dereference void *");

    if (transparent_pointers && pointee_tsuki_type.IsAggregateType()) {
      child_is_deref_of_parent = false;
      bool tmp_child_is_deref_of_parent = false;
      return pointee_tsuki_type.GetChildCompilerTypeAtIndex(
          exe_ctx, idx, transparent_pointers, omit_empty_base_classes,
          ignore_array_bounds, child_name, child_byte_size, child_byte_offset,
          child_bitfield_bit_size, child_bitfield_bit_offset,
          child_is_base_class, tmp_child_is_deref_of_parent, valobj,
          language_flags);
    }
    child_is_deref_of_parent = true;

    const char *parent_name = valobj ? valobj->GetName().GetCString() : nullptr;
    if (parent_name) {
      child_name.assign(1, '*');
      child_name += parent_name;
    }

    // We have a pointer to an simple type
    if (idx == 0) {
      auto size_or_err = pointee_tsuki_type.GetByteSize(get_exe_scope());
      if (!size_or_err)
        return size_or_err.takeError();
      child_byte_size = *size_or_err;
      child_byte_offset = 0;
      return pointee_tsuki_type;
    }
    break;
  }

  case tsuki::Type::LValueReference:
  case tsuki::Type::RValueReference: {
    if (!idx_is_valid)
      return llvm::createStringError("invalid index");
    const tsuki::ReferenceType *reference_type =
        llvm::cast<tsuki::ReferenceType>(
            RemoveWrappingTypes(GetQualType(type)).getTypePtr());
    CompilerType pointee_tsuki_type = GetType(reference_type->getPointeeType());
    if (transparent_pointers && pointee_tsuki_type.IsAggregateType()) {
      child_is_deref_of_parent = false;
      bool tmp_child_is_deref_of_parent = false;
      return pointee_tsuki_type.GetChildCompilerTypeAtIndex(
          exe_ctx, idx, transparent_pointers, omit_empty_base_classes,
          ignore_array_bounds, child_name, child_byte_size, child_byte_offset,
          child_bitfield_bit_size, child_bitfield_bit_offset,
          child_is_base_class, tmp_child_is_deref_of_parent, valobj,
          language_flags);
    }
    const char *parent_name = valobj ? valobj->GetName().GetCString() : nullptr;
    if (parent_name) {
      child_name.assign(1, '&');
      child_name += parent_name;
    }

    // We have a pointer to an simple type
    if (idx == 0) {
      auto size_or_err = pointee_tsuki_type.GetByteSize(get_exe_scope());
      if (!size_or_err)
        return size_or_err.takeError();
      child_byte_size = *size_or_err;
      child_byte_offset = 0;
      return pointee_tsuki_type;
    }
  } break;

  default:
    break;
  }
  return llvm::createStringError("cannot enumerate children");
}

uint32_t TypeSystemTsuki::GetIndexForRecordBase(
    const tsuki::RecordDecl *record_decl,
    const tsuki::CXXBaseSpecifier *base_spec,
    bool omit_empty_base_classes) {
  uint32_t child_idx = 0;

  const tsuki::CXXRecordDecl *cxx_record_decl =
      llvm::dyn_cast<tsuki::CXXRecordDecl>(record_decl);

  if (cxx_record_decl) {
    tsuki::CXXRecordDecl::base_class_const_iterator base_class, base_class_end;
    for (base_class = cxx_record_decl->bases_begin(),
        base_class_end = cxx_record_decl->bases_end();
         base_class != base_class_end; ++base_class) {
      if (omit_empty_base_classes) {
        if (BaseSpecifierIsEmpty(base_class))
          continue;
      }

      if (base_class == base_spec)
        return child_idx;
      ++child_idx;
    }
  }

  return UINT32_MAX;
}

uint32_t TypeSystemTsuki::GetIndexForRecordChild(
    const tsuki::RecordDecl *record_decl, tsuki::NamedDecl *canonical_decl,
    bool omit_empty_base_classes) {
  uint32_t child_idx = TypeSystemTsuki::GetNumBaseClasses(
      llvm::dyn_cast<tsuki::CXXRecordDecl>(record_decl),
      omit_empty_base_classes);

  tsuki::RecordDecl::field_iterator field, field_end;
  for (field = record_decl->field_begin(), field_end = record_decl->field_end();
       field != field_end; ++field, ++child_idx) {
    if (field->getCanonicalDecl() == canonical_decl)
      return child_idx;
  }

  return UINT32_MAX;
}

// Look for a child member (doesn't include base classes, but it does include
// their members) in the type hierarchy. Returns an index path into
// "tsuki_type" on how to reach the appropriate member.
//
//    class A
//    {
//    public:
//        int m_a;
//        int m_b;
//    };
//
//    class B
//    {
//    };
//
//    class C :
//        public B,
//        public A
//    {
//    };
//
// If we have a tsuki type that describes "class C", and we wanted to looked
// "m_b" in it:
//
// With omit_empty_base_classes == false we would get an integer array back
// with: { 1,  1 } The first index 1 is the child index for "class A" within
// class C The second index 1 is the child index for "m_b" within class A
//
// With omit_empty_base_classes == true we would get an integer array back
// with: { 0,  1 } The first index 0 is the child index for "class A" within
// class C (since class B doesn't have any members it doesn't count) The second
// index 1 is the child index for "m_b" within class A

size_t TypeSystemTsuki::GetIndexOfChildMemberWithName(
    lldb::opaque_compiler_type_t type, llvm::StringRef name,
    bool omit_empty_base_classes, std::vector<uint32_t> &child_indexes) {
  if (type && !name.empty()) {
    tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));
    const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
    switch (type_class) {
    case tsuki::Type::Record:
      if (GetCompleteType(type)) {
        const tsuki::RecordType *record_type =
            llvm::cast<tsuki::RecordType>(qual_type.getTypePtr());
        const tsuki::RecordDecl *record_decl =
            record_type->getDecl()->getDefinitionOrSelf();

        assert(record_decl);
        uint32_t child_idx = 0;

        const tsuki::CXXRecordDecl *cxx_record_decl =
            llvm::dyn_cast<tsuki::CXXRecordDecl>(record_decl);

        // Try and find a field that matches NAME
        tsuki::RecordDecl::field_iterator field, field_end;
        for (field = record_decl->field_begin(),
            field_end = record_decl->field_end();
             field != field_end; ++field, ++child_idx) {
          llvm::StringRef field_name = field->getName();
          if (field_name.empty()) {
            CompilerType field_type = GetType(field->getType());
            std::vector<uint32_t> save_indices = child_indexes;
            child_indexes.push_back(
                child_idx + TypeSystemTsuki::GetNumBaseClasses(
                                cxx_record_decl, omit_empty_base_classes));
            if (field_type.GetIndexOfChildMemberWithName(
                    name, omit_empty_base_classes, child_indexes))
              return child_indexes.size();
            child_indexes = std::move(save_indices);
          } else if (field_name == name) {
            // We have to add on the number of base classes to this index!
            child_indexes.push_back(
                child_idx + TypeSystemTsuki::GetNumBaseClasses(
                                cxx_record_decl, omit_empty_base_classes));
            return child_indexes.size();
          }
        }

        if (cxx_record_decl) {
          const tsuki::RecordDecl *parent_record_decl = cxx_record_decl;

          // Didn't find things easily, lets let tsuki do its thang...
          tsuki::IdentifierInfo &ident_ref = getASTContext().Idents.get(name);
          tsuki::DeclarationName decl_name(&ident_ref);

          tsuki::CXXBasePaths paths;
          if (cxx_record_decl->lookupInBases(
                  [decl_name](const tsuki::CXXBaseSpecifier *specifier,
                              tsuki::CXXBasePath &path) {
                    CXXRecordDecl *record =
                      specifier->getType()->getAsCXXRecordDecl();
                    auto r = record->lookup(decl_name);
                    path.Decls = r.begin();
                    return !r.empty();
                  },
                  paths)) {
            tsuki::CXXBasePaths::const_paths_iterator path,
                path_end = paths.end();
            for (path = paths.begin(); path != path_end; ++path) {
              const size_t num_path_elements = path->size();
              for (size_t e = 0; e < num_path_elements; ++e) {
                tsuki::CXXBasePathElement elem = (*path)[e];

                child_idx = GetIndexForRecordBase(parent_record_decl, elem.Base,
                                                  omit_empty_base_classes);
                if (child_idx == UINT32_MAX) {
                  child_indexes.clear();
                  return 0;
                } else {
                  child_indexes.push_back(child_idx);
                  parent_record_decl = elem.Base->getType()
                                           ->castAs<tsuki::RecordType>()
                                           ->getDecl()
                                           ->getDefinitionOrSelf();
                }
              }
              for (tsuki::DeclContext::lookup_iterator I = path->Decls, E;
                   I != E; ++I) {
                child_idx = GetIndexForRecordChild(
                    parent_record_decl, *I, omit_empty_base_classes);
                if (child_idx == UINT32_MAX) {
                  child_indexes.clear();
                  return 0;
                } else {
                  child_indexes.push_back(child_idx);
                }
              }
            }
            return child_indexes.size();
          }
        }
      }
      break;

    case tsuki::Type::ObjCObject:
    case tsuki::Type::ObjCInterface:
      if (GetCompleteType(type)) {
        llvm::StringRef name_sref(name);
        const tsuki::ObjCObjectType *objc_class_type =
            llvm::dyn_cast<tsuki::ObjCObjectType>(qual_type.getTypePtr());
        assert(objc_class_type);
        if (objc_class_type) {
          uint32_t child_idx = 0;
          tsuki::ObjCInterfaceDecl *class_interface_decl =
              objc_class_type->getInterface();

          if (class_interface_decl) {
            tsuki::ObjCInterfaceDecl::ivar_iterator ivar_pos,
                ivar_end = class_interface_decl->ivar_end();
            tsuki::ObjCInterfaceDecl *superclass_interface_decl =
                class_interface_decl->getSuperClass();

            for (ivar_pos = class_interface_decl->ivar_begin();
                 ivar_pos != ivar_end; ++ivar_pos, ++child_idx) {
              const tsuki::ObjCIvarDecl *ivar_decl = *ivar_pos;

              if (ivar_decl->getName() == name_sref) {
                if ((!omit_empty_base_classes && superclass_interface_decl) ||
                    (omit_empty_base_classes &&
                     ObjCDeclHasIVars(superclass_interface_decl)))
                  ++child_idx;

                child_indexes.push_back(child_idx);
                return child_indexes.size();
              }
            }

            if (superclass_interface_decl) {
              // The super class index is always zero for ObjC classes, so we
              // push it onto the child indexes in case we find an ivar in our
              // superclass...
              child_indexes.push_back(0);

              CompilerType superclass_tsuki_type =
                  GetType(getASTContext().getObjCInterfaceType(
                      superclass_interface_decl));
              if (superclass_tsuki_type.GetIndexOfChildMemberWithName(
                      name, omit_empty_base_classes, child_indexes)) {
                // We did find an ivar in a superclass so just return the
                // results!
                return child_indexes.size();
              }

              // We didn't find an ivar matching "name" in our superclass, pop
              // the superclass zero index that we pushed on above.
              child_indexes.pop_back();
            }
          }
        }
      }
      break;

    case tsuki::Type::ObjCObjectPointer: {
      CompilerType objc_object_tsuki_type = GetType(
          llvm::cast<tsuki::ObjCObjectPointerType>(qual_type.getTypePtr())
              ->getPointeeType());
      return objc_object_tsuki_type.GetIndexOfChildMemberWithName(
          name, omit_empty_base_classes, child_indexes);
    } break;

    case tsuki::Type::LValueReference:
    case tsuki::Type::RValueReference: {
      const tsuki::ReferenceType *reference_type =
          llvm::cast<tsuki::ReferenceType>(qual_type.getTypePtr());
      tsuki::QualType pointee_type(reference_type->getPointeeType());
      CompilerType pointee_tsuki_type = GetType(pointee_type);

      if (pointee_tsuki_type.IsAggregateType()) {
        return pointee_tsuki_type.GetIndexOfChildMemberWithName(
            name, omit_empty_base_classes, child_indexes);
      }
    } break;

    case tsuki::Type::Pointer: {
      CompilerType pointee_tsuki_type(GetPointeeType(type));

      if (pointee_tsuki_type.IsAggregateType()) {
        return pointee_tsuki_type.GetIndexOfChildMemberWithName(
            name, omit_empty_base_classes, child_indexes);
      }
    } break;

    default:
      break;
    }
  }
  return 0;
}

// Get the index of the child of "tsuki_type" whose name matches. This function
// doesn't descend into the children, but only looks one level deep and name
// matches can include base class names.

llvm::Expected<uint32_t>
TypeSystemTsuki::GetIndexOfChildWithName(lldb::opaque_compiler_type_t type,
                                         llvm::StringRef name,
                                         bool omit_empty_base_classes) {
  if (type && !name.empty()) {
    tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));

    const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();

    switch (type_class) {
    case tsuki::Type::Record:
      if (GetCompleteType(type)) {
        const tsuki::RecordType *record_type =
            llvm::cast<tsuki::RecordType>(qual_type.getTypePtr());
        const tsuki::RecordDecl *record_decl =
            record_type->getDecl()->getDefinitionOrSelf();

        assert(record_decl);
        uint32_t child_idx = 0;

        const tsuki::CXXRecordDecl *cxx_record_decl =
            llvm::dyn_cast<tsuki::CXXRecordDecl>(record_decl);

        if (cxx_record_decl) {
          tsuki::CXXRecordDecl::base_class_const_iterator base_class,
              base_class_end;
          for (base_class = cxx_record_decl->bases_begin(),
              base_class_end = cxx_record_decl->bases_end();
               base_class != base_class_end; ++base_class) {
            // Skip empty base classes
            tsuki::CXXRecordDecl *base_class_decl =
                llvm::cast<tsuki::CXXRecordDecl>(
                    base_class->getType()
                        ->castAs<tsuki::RecordType>()
                        ->getDecl())
                    ->getDefinitionOrSelf();
            if (omit_empty_base_classes &&
                !TypeSystemTsuki::RecordHasFields(base_class_decl))
              continue;

            CompilerType base_class_tsuki_type = GetType(base_class->getType());
            std::string base_class_type_name(
                base_class_tsuki_type.GetTypeName().AsCString(""));
            if (base_class_type_name == name)
              return child_idx;
            ++child_idx;
          }
        }

        // Try and find a field that matches NAME
        tsuki::RecordDecl::field_iterator field, field_end;
        for (field = record_decl->field_begin(),
            field_end = record_decl->field_end();
             field != field_end; ++field, ++child_idx) {
          if (field->getName() == name)
            return child_idx;
        }
      }
      break;

    case tsuki::Type::ObjCObject:
    case tsuki::Type::ObjCInterface:
      if (GetCompleteType(type)) {
        const tsuki::ObjCObjectType *objc_class_type =
            llvm::dyn_cast<tsuki::ObjCObjectType>(qual_type.getTypePtr());
        assert(objc_class_type);
        if (objc_class_type) {
          uint32_t child_idx = 0;
          tsuki::ObjCInterfaceDecl *class_interface_decl =
              objc_class_type->getInterface();

          if (class_interface_decl) {
            tsuki::ObjCInterfaceDecl::ivar_iterator ivar_pos,
                ivar_end = class_interface_decl->ivar_end();
            tsuki::ObjCInterfaceDecl *superclass_interface_decl =
                class_interface_decl->getSuperClass();

            for (ivar_pos = class_interface_decl->ivar_begin();
                 ivar_pos != ivar_end; ++ivar_pos, ++child_idx) {
              const tsuki::ObjCIvarDecl *ivar_decl = *ivar_pos;

              if (ivar_decl->getName() == name) {
                if ((!omit_empty_base_classes && superclass_interface_decl) ||
                    (omit_empty_base_classes &&
                     ObjCDeclHasIVars(superclass_interface_decl)))
                  ++child_idx;

                return child_idx;
              }
            }

            if (superclass_interface_decl) {
              if (superclass_interface_decl->getName() == name)
                return 0;
            }
          }
        }
      }
      break;

    case tsuki::Type::ObjCObjectPointer: {
      CompilerType pointee_tsuki_type = GetType(
          llvm::cast<tsuki::ObjCObjectPointerType>(qual_type.getTypePtr())
              ->getPointeeType());
      return pointee_tsuki_type.GetIndexOfChildWithName(
          name, omit_empty_base_classes);
    } break;

    case tsuki::Type::LValueReference:
    case tsuki::Type::RValueReference: {
      const tsuki::ReferenceType *reference_type =
          llvm::cast<tsuki::ReferenceType>(qual_type.getTypePtr());
      CompilerType pointee_type = GetType(reference_type->getPointeeType());

      if (pointee_type.IsAggregateType()) {
        return pointee_type.GetIndexOfChildWithName(name,
                                                    omit_empty_base_classes);
      }
    } break;

    case tsuki::Type::Pointer: {
      const tsuki::PointerType *pointer_type =
          llvm::cast<tsuki::PointerType>(qual_type.getTypePtr());
      CompilerType pointee_type = GetType(pointer_type->getPointeeType());

      if (pointee_type.IsAggregateType()) {
        return pointee_type.GetIndexOfChildWithName(name,
                                                    omit_empty_base_classes);
      }
    } break;

    default:
      break;
    }
  }
  return llvm::createStringErrorV("type has no child named '{0}'", name);
}

CompilerType
TypeSystemTsuki::GetDirectNestedTypeWithName(lldb::opaque_compiler_type_t type,
                                             llvm::StringRef name) {
  if (!type || name.empty())
    return CompilerType();

  tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();

  switch (type_class) {
  case tsuki::Type::Record: {
    if (!GetCompleteType(type))
      return CompilerType();
    const tsuki::RecordType *record_type =
        llvm::cast<tsuki::RecordType>(qual_type.getTypePtr());
    const tsuki::RecordDecl *record_decl =
        record_type->getDecl()->getDefinitionOrSelf();

    tsuki::DeclarationName decl_name(&getASTContext().Idents.get(name));
    for (NamedDecl *decl : record_decl->lookup(decl_name)) {
      if (auto *tag_decl = dyn_cast<tsuki::TagDecl>(decl))
        return GetType(getASTContext().getCanonicalTagType(tag_decl));
      if (auto *typedef_decl = dyn_cast<tsuki::TypedefNameDecl>(decl))
        return GetType(getASTContext().getTypedefType(
            ElaboratedTypeKeyword::None, /*Qualifier=*/std::nullopt,
            typedef_decl));
    }
    break;
  }
  default:
    break;
  }
  return CompilerType();
}

bool TypeSystemTsuki::IsTemplateType(lldb::opaque_compiler_type_t type) {
  if (!type)
    return false;
  CompilerType ct(weak_from_this(), type);
  const tsuki::Type *tsuki_type = TsukiUtil::GetQualType(ct).getTypePtr();
  if (auto *cxx_record_decl = dyn_cast<tsuki::TagType>(tsuki_type))
    return isa<tsuki::ClassTemplateSpecializationDecl>(
        cxx_record_decl->getDecl());
  return false;
}

size_t
TypeSystemTsuki::GetNumTemplateArguments(lldb::opaque_compiler_type_t type,
                                         bool expand_pack) {
  if (!type)
    return 0;

  tsuki::QualType qual_type = RemoveWrappingTypes(GetCanonicalQualType(type));
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Record:
    if (GetCompleteType(type)) {
      const tsuki::CXXRecordDecl *cxx_record_decl =
          qual_type->getAsCXXRecordDecl();
      if (cxx_record_decl) {
        const tsuki::ClassTemplateSpecializationDecl *template_decl =
            llvm::dyn_cast<tsuki::ClassTemplateSpecializationDecl>(
                cxx_record_decl);
        if (template_decl) {
          const auto &template_arg_list = template_decl->getTemplateArgs();
          size_t num_args = template_arg_list.size();
          assert(num_args && "template specialization without any args");
          if (expand_pack && num_args) {
            const auto &pack = template_arg_list[num_args - 1];
            if (pack.getKind() == tsuki::TemplateArgument::Pack)
              num_args += pack.pack_size() - 1;
          }
          return num_args;
        }
      }
    }
    break;

  default:
    break;
  }

  return 0;
}

const tsuki::ClassTemplateSpecializationDecl *
TypeSystemTsuki::GetAsTemplateSpecialization(
    lldb::opaque_compiler_type_t type) {
  if (!type)
    return nullptr;

  tsuki::QualType qual_type(RemoveWrappingTypes(GetCanonicalQualType(type)));
  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Record: {
    if (! GetCompleteType(type))
      return nullptr;
    const tsuki::CXXRecordDecl *cxx_record_decl =
        qual_type->getAsCXXRecordDecl();
    if (!cxx_record_decl)
      return nullptr;
    return llvm::dyn_cast<tsuki::ClassTemplateSpecializationDecl>(
        cxx_record_decl);
  }

  default:
    return nullptr;
  }
}

const TemplateArgument *
GetNthTemplateArgument(const tsuki::ClassTemplateSpecializationDecl *decl,
                       size_t idx, bool expand_pack) {
  const auto &args = decl->getTemplateArgs();
  const size_t args_size = args.size();

  assert(args_size && "template specialization without any args");
  if (!args_size)
    return nullptr;

  const size_t last_idx = args_size - 1;

  // We're asked for a template argument that can't be a parameter pack, so
  // return it without worrying about 'expand_pack'.
  if (idx < last_idx)
    return &args[idx];

  // We're asked for the last template argument but we don't want/need to
  // expand it.
  if (!expand_pack || args[last_idx].getKind() != tsuki::TemplateArgument::Pack)
    return idx >= args.size() ? nullptr : &args[idx];

  // Index into the expanded pack.
  // Note that 'idx' counts from the beginning of all template arguments
  // (including the ones preceding the parameter pack).
  const auto &pack = args[last_idx];
  const size_t pack_idx = idx - last_idx;
  if (pack_idx >= pack.pack_size())
    return nullptr;
  return &pack.pack_elements()[pack_idx];
}

lldb::TemplateArgumentKind
TypeSystemTsuki::GetTemplateArgumentKind(lldb::opaque_compiler_type_t type,
                                         size_t arg_idx, bool expand_pack) {
  const tsuki::ClassTemplateSpecializationDecl *template_decl =
      GetAsTemplateSpecialization(type);
  if (!template_decl)
    return eTemplateArgumentKindNull;

  const auto *arg = GetNthTemplateArgument(template_decl, arg_idx, expand_pack);
  if (!arg)
    return eTemplateArgumentKindNull;

  switch (arg->getKind()) {
  case tsuki::TemplateArgument::Null:
    return eTemplateArgumentKindNull;

  case tsuki::TemplateArgument::NullPtr:
    return eTemplateArgumentKindNullPtr;

  case tsuki::TemplateArgument::Type:
    return eTemplateArgumentKindType;

  case tsuki::TemplateArgument::Declaration:
    return eTemplateArgumentKindDeclaration;

  case tsuki::TemplateArgument::Integral:
    return eTemplateArgumentKindIntegral;

  case tsuki::TemplateArgument::Template:
    return eTemplateArgumentKindTemplate;

  case tsuki::TemplateArgument::TemplateExpansion:
    return eTemplateArgumentKindTemplateExpansion;

  case tsuki::TemplateArgument::Expression:
    return eTemplateArgumentKindExpression;

  case tsuki::TemplateArgument::Pack:
    return eTemplateArgumentKindPack;

  case tsuki::TemplateArgument::StructuralValue:
    return eTemplateArgumentKindStructuralValue;
  }
  llvm_unreachable("Unhandled tsuki::TemplateArgument::ArgKind");
}

CompilerType
TypeSystemTsuki::GetTypeTemplateArgument(lldb::opaque_compiler_type_t type,
                                         size_t idx, bool expand_pack) {
  const tsuki::ClassTemplateSpecializationDecl *template_decl =
      GetAsTemplateSpecialization(type);
  if (!template_decl)
    return CompilerType();

  const auto *arg = GetNthTemplateArgument(template_decl, idx, expand_pack);
  if (!arg || arg->getKind() != tsuki::TemplateArgument::Type)
    return CompilerType();

  return GetType(arg->getAsType());
}

std::optional<CompilerType::IntegralTemplateArgument>
TypeSystemTsuki::GetIntegralTemplateArgument(lldb::opaque_compiler_type_t type,
                                             size_t idx, bool expand_pack) {
  const tsuki::ClassTemplateSpecializationDecl *template_decl =
      GetAsTemplateSpecialization(type);
  if (!template_decl)
    return std::nullopt;

  const auto *arg = GetNthTemplateArgument(template_decl, idx, expand_pack);
  if (!arg)
    return std::nullopt;

  switch (arg->getKind()) {
  case tsuki::TemplateArgument::Integral:
    return {{arg->getAsIntegral(), GetType(arg->getIntegralType())}};
  case tsuki::TemplateArgument::StructuralValue: {
    tsuki::APValue value = arg->getAsStructuralValue();
    CompilerType type = GetType(arg->getStructuralValueType());

    if (value.isFloat())
      return {{value.getFloat(), type}};

    if (value.isInt())
      return {{value.getInt(), type}};

    return std::nullopt;
  }
  default:
    return std::nullopt;
  }
}

CompilerType TypeSystemTsuki::GetTypeForFormatters(void *type) {
  if (type)
    return TsukiUtil::RemoveFastQualifiers(CompilerType(weak_from_this(), type));
  return CompilerType();
}

bool TypeSystemTsuki::IsPromotableIntegerType(
    lldb::opaque_compiler_type_t type) {
  tsuki::QualType qual_type(GetCanonicalQualType(type));
  return getASTContext().isPromotableIntegerType(qual_type);
}

CompilerType
TypeSystemTsuki::GetPromotedIntegerType(lldb::opaque_compiler_type_t type) {
  if (!IsPromotableIntegerType(type))
    return CompilerType();
  tsuki::QualType qual_type(GetCanonicalQualType(type));
  return GetType(getASTContext().getPromotedIntegerType(qual_type));
}

tsuki::EnumDecl *TypeSystemTsuki::GetAsEnumDecl(const CompilerType &type) {
  const tsuki::EnumType *enutype =
      llvm::dyn_cast<tsuki::EnumType>(TsukiUtil::GetCanonicalQualType(type));
  if (enutype)
    return enutype->getDecl()->getDefinitionOrSelf();
  return nullptr;
}

tsuki::RecordDecl *TypeSystemTsuki::GetAsRecordDecl(const CompilerType &type) {
  const tsuki::RecordType *record_type =
      llvm::dyn_cast<tsuki::RecordType>(TsukiUtil::GetCanonicalQualType(type));
  if (record_type)
    return record_type->getDecl()->getDefinitionOrSelf();
  return nullptr;
}

tsuki::TagDecl *TypeSystemTsuki::GetAsTagDecl(const CompilerType &type) {
  return TsukiUtil::GetAsTagDecl(type);
}

tsuki::TypedefNameDecl *
TypeSystemTsuki::GetAsTypedefDecl(const CompilerType &type) {
  const tsuki::TypedefType *typedef_type =
      llvm::dyn_cast<tsuki::TypedefType>(TsukiUtil::GetQualType(type));
  if (typedef_type)
    return typedef_type->getDecl();
  return nullptr;
}

tsuki::CXXRecordDecl *
TypeSystemTsuki::GetAsCXXRecordDecl(lldb::opaque_compiler_type_t type) {
  return GetCanonicalQualType(type)->getAsCXXRecordDecl();
}

tsuki::ObjCInterfaceDecl *
TypeSystemTsuki::GetAsObjCInterfaceDecl(const CompilerType &type) {
  const tsuki::ObjCObjectType *objc_class_type =
      llvm::dyn_cast<tsuki::ObjCObjectType>(
          TsukiUtil::GetCanonicalQualType(type));
  if (objc_class_type)
    return objc_class_type->getInterface();
  return nullptr;
}

tsuki::FieldDecl *TypeSystemTsuki::AddFieldToRecordType(
    const CompilerType &type, llvm::StringRef name,
    const CompilerType &field_tsuki_type, uint32_t bitfield_bit_size) {
  if (!type.IsValid() || !field_tsuki_type.IsValid())
    return nullptr;
  auto ast = type.GetTypeSystem<TypeSystemTsuki>();
  if (!ast)
    return nullptr;
  tsuki::ASTContext &tsuki_ast = ast->getASTContext();
  tsuki::IdentifierInfo *ident = nullptr;
  if (!name.empty())
    ident = &tsuki_ast.Idents.get(name);

  tsuki::FieldDecl *field = nullptr;

  tsuki::Expr *bit_width = nullptr;
  if (bitfield_bit_size != 0) {
    if (tsuki_ast.IntTy.isNull()) {
      LLDB_LOG(GetLog(LLDBLog::Expressions),
               "builtin ASTContext types have not been initialized");
      return nullptr;
    }

    llvm::APInt bitfield_bit_size_apint(tsuki_ast.getTypeSize(tsuki_ast.IntTy),
                                        bitfield_bit_size);
    bit_width = new (tsuki_ast)
        tsuki::IntegerLiteral(tsuki_ast, bitfield_bit_size_apint,
                              tsuki_ast.IntTy, tsuki::SourceLocation());
    bit_width = tsuki::ConstantExpr::Create(
        tsuki_ast, bit_width, APValue(llvm::APSInt(bitfield_bit_size_apint)));
  }

  tsuki::RecordDecl *record_decl = ast->GetAsRecordDecl(type);
  if (record_decl) {
    field = tsuki::FieldDecl::CreateDeserialized(tsuki_ast, GlobalDeclID());
    field->setDeclContext(record_decl);
    field->setDeclName(ident);
    field->setType(TsukiUtil::GetQualType(field_tsuki_type));
    if (bit_width)
      field->setBitWidth(bit_width);
    SetMemberOwningModule(field, record_decl);

    if (name.empty()) {
      // Determine whether this field corresponds to an anonymous struct or
      // union.
      if (const tsuki::TagType *TagT =
              field->getType()->getAs<tsuki::TagType>()) {
        if (tsuki::RecordDecl *Rec =
                llvm::dyn_cast<tsuki::RecordDecl>(TagT->getDecl()))
          if (!Rec->getDeclName()) {
            Rec->setAnonymousStructOrUnion(true);
            field->setImplicit();
          }
      }
    }

    if (field) {
      field->setAccess(AS_public);

      record_decl->addDecl(field);

      VerifyDecl(field);
    }
  } else {
    tsuki::ObjCInterfaceDecl *class_interface_decl =
        ast->GetAsObjCInterfaceDecl(type);

    if (class_interface_decl) {
      const bool is_synthesized = false;

      field_tsuki_type.GetCompleteType();

      auto *ivar =
          tsuki::ObjCIvarDecl::CreateDeserialized(tsuki_ast, GlobalDeclID());
      ivar->setDeclContext(class_interface_decl);
      ivar->setDeclName(ident);
      ivar->setType(TsukiUtil::GetQualType(field_tsuki_type));
      ivar->setAccessControl(ObjCIvarDecl::AccessControl::Public);
      if (bit_width)
        ivar->setBitWidth(bit_width);
      ivar->setSynthesize(is_synthesized);
      field = ivar;
      SetMemberOwningModule(field, class_interface_decl);

      if (field) {
        class_interface_decl->addDecl(field);

        VerifyDecl(field);
      }
    }
  }
  return field;
}

void TypeSystemTsuki::BuildIndirectFields(const CompilerType &type) {
  if (!type)
    return;

  auto ast = type.GetTypeSystem<TypeSystemTsuki>();
  if (!ast)
    return;

  tsuki::RecordDecl *record_decl = ast->GetAsRecordDecl(type);

  if (!record_decl)
    return;

  typedef llvm::SmallVector<tsuki::IndirectFieldDecl *, 1> IndirectFieldVector;

  IndirectFieldVector indirect_fields;
  tsuki::RecordDecl::field_iterator field_pos;
  tsuki::RecordDecl::field_iterator field_end_pos = record_decl->field_end();
  tsuki::RecordDecl::field_iterator last_field_pos = field_end_pos;
  for (field_pos = record_decl->field_begin(); field_pos != field_end_pos;
       last_field_pos = field_pos++) {
    if (field_pos->isAnonymousStructOrUnion()) {
      tsuki::QualType field_qual_type = field_pos->getType();

      const tsuki::RecordType *field_record_type =
          field_qual_type->getAs<tsuki::RecordType>();

      if (!field_record_type)
        continue;

      tsuki::RecordDecl *field_record_decl =
          field_record_type->getDecl()->getDefinition();

      if (!field_record_decl)
        continue;

      for (tsuki::RecordDecl::decl_iterator
               di = field_record_decl->decls_begin(),
               de = field_record_decl->decls_end();
           di != de; ++di) {
        if (tsuki::FieldDecl *nested_field_decl =
                llvm::dyn_cast<tsuki::FieldDecl>(*di)) {
          tsuki::NamedDecl **chain =
              new (ast->getASTContext()) tsuki::NamedDecl *[2];
          chain[0] = *field_pos;
          chain[1] = nested_field_decl;
          tsuki::IndirectFieldDecl *indirect_field =
              tsuki::IndirectFieldDecl::Create(
                  ast->getASTContext(), record_decl, tsuki::SourceLocation(),
                  nested_field_decl->getIdentifier(),
                  nested_field_decl->getType(), {chain, 2});
          SetMemberOwningModule(indirect_field, record_decl);

          indirect_field->setImplicit();

          indirect_field->setAccess(AS_public);

          indirect_fields.push_back(indirect_field);
        } else if (tsuki::IndirectFieldDecl *nested_indirect_field_decl =
                       llvm::dyn_cast<tsuki::IndirectFieldDecl>(*di)) {
          size_t nested_chain_size =
              nested_indirect_field_decl->getChainingSize();
          tsuki::NamedDecl **chain = new (ast->getASTContext())
              tsuki::NamedDecl *[nested_chain_size + 1];
          chain[0] = *field_pos;

          int chain_index = 1;
          for (tsuki::IndirectFieldDecl::chain_iterator
                   nci = nested_indirect_field_decl->chain_begin(),
                   nce = nested_indirect_field_decl->chain_end();
               nci < nce; ++nci) {
            chain[chain_index] = *nci;
            chain_index++;
          }

          tsuki::IndirectFieldDecl *indirect_field =
              tsuki::IndirectFieldDecl::Create(
                  ast->getASTContext(), record_decl, tsuki::SourceLocation(),
                  nested_indirect_field_decl->getIdentifier(),
                  nested_indirect_field_decl->getType(),
                  {chain, nested_chain_size + 1});
          SetMemberOwningModule(indirect_field, record_decl);

          indirect_field->setImplicit();

          indirect_field->setAccess(AS_public);

          indirect_fields.push_back(indirect_field);
        }
      }
    }
  }

  // Check the last field to see if it has an incomplete array type as its last
  // member and if it does, the tell the record decl about it
  if (last_field_pos != field_end_pos) {
    if (last_field_pos->getType()->isIncompleteArrayType())
      record_decl->hasFlexibleArrayMember();
  }

  for (IndirectFieldVector::iterator ifi = indirect_fields.begin(),
                                     ife = indirect_fields.end();
       ifi < ife; ++ifi) {
    record_decl->addDecl(*ifi);
  }
}

void TypeSystemTsuki::SetIsPacked(const CompilerType &type) {
  if (type) {
    auto ast = type.GetTypeSystem<TypeSystemTsuki>();
    if (ast) {
      tsuki::RecordDecl *record_decl = GetAsRecordDecl(type);

      if (!record_decl)
        return;

      record_decl->addAttr(
          tsuki::PackedAttr::CreateImplicit(ast->getASTContext()));
    }
  }
}

tsuki::VarDecl *
TypeSystemTsuki::AddVariableToRecordType(const CompilerType &type,
                                         llvm::StringRef name,
                                         const CompilerType &var_type) {
  if (!type.IsValid() || !var_type.IsValid())
    return nullptr;

  auto ast = type.GetTypeSystem<TypeSystemTsuki>();
  if (!ast)
    return nullptr;

  tsuki::RecordDecl *record_decl = ast->GetAsRecordDecl(type);
  if (!record_decl)
    return nullptr;

  tsuki::VarDecl *var_decl = nullptr;
  tsuki::IdentifierInfo *ident = nullptr;
  if (!name.empty())
    ident = &ast->getASTContext().Idents.get(name);

  var_decl =
      tsuki::VarDecl::CreateDeserialized(ast->getASTContext(), GlobalDeclID());
  var_decl->setDeclContext(record_decl);
  var_decl->setDeclName(ident);
  var_decl->setType(TsukiUtil::GetQualType(var_type));
  var_decl->setStorageClass(tsuki::SC_Static);
  SetMemberOwningModule(var_decl, record_decl);
  if (!var_decl)
    return nullptr;

  var_decl->setAccess(AS_public);
  record_decl->addDecl(var_decl);

  VerifyDecl(var_decl);

  return var_decl;
}

void TypeSystemTsuki::SetIntegerInitializerForVariable(
    VarDecl *var, const llvm::APInt &init_value) {
  assert(!var->hasInit() && "variable already initialized");

  tsuki::ASTContext &ast = var->getASTContext();
  QualType qt = var->getType();
  assert(qt->isIntegralOrEnumerationType() &&
         "only integer or enum types supported");
  // If the variable is an enum type, take the underlying integer type as
  // the type of the integer literal.
  if (const EnumType *enum_type = qt->getAs<EnumType>()) {
    const EnumDecl *enum_decl = enum_type->getDecl()->getDefinitionOrSelf();
    qt = enum_decl->getIntegerType();
  }
  // Bools are handled separately because the tsuki AST printer handles bools
  // separately from other integral types.
  if (qt->isSpecificBuiltinType(BuiltinType::Bool)) {
    var->setInit(CXXBoolLiteralExpr::Create(
        ast, !init_value.isZero(), qt.getUnqualifiedType(), SourceLocation()));
  } else {
    var->setInit(IntegerLiteral::Create(
        ast, init_value, qt.getUnqualifiedType(), SourceLocation()));
  }
}

void TypeSystemTsuki::SetFloatingInitializerForVariable(
    tsuki::VarDecl *var, const llvm::APFloat &init_value) {
  assert(!var->hasInit() && "variable already initialized");

  tsuki::ASTContext &ast = var->getASTContext();
  QualType qt = var->getType();
  assert(qt->isFloatingType() && "only floating point types supported");
  var->setInit(FloatingLiteral::Create(
      ast, init_value, true, qt.getUnqualifiedType(), SourceLocation()));
}

llvm::SmallVector<tsuki::ParmVarDecl *>
TypeSystemTsuki::CreateParameterDeclarations(
    tsuki::FunctionDecl *func, const tsuki::FunctionProtoType &prototype,
    const llvm::SmallVector<llvm::StringRef> &parameter_names) {
  assert(func);
  assert(parameter_names.empty() ||
         parameter_names.size() == prototype.getNumParams());

  llvm::SmallVector<tsuki::ParmVarDecl *> params;
  for (unsigned param_index = 0; param_index < prototype.getNumParams();
       ++param_index) {
    llvm::StringRef name =
        !parameter_names.empty() ? parameter_names[param_index] : "";

    auto *param =
        CreateParameterDeclaration(func, /*owning_module=*/{}, name.data(),
                                   GetType(prototype.getParamType(param_index)),
                                   tsuki::SC_None, /*add_decl=*/false);
    assert(param);

    params.push_back(param);
  }

  return params;
}

tsuki::CXXMethodDecl *TypeSystemTsuki::AddMethodToCXXRecordType(
    lldb::opaque_compiler_type_t type, llvm::StringRef name,
    llvm::StringRef asm_label, const CompilerType &method_tsuki_type,
    bool is_virtual, bool is_static, bool is_inline, bool is_explicit,
    bool is_attr_used, bool is_artificial) {
  if (!type || !method_tsuki_type.IsValid() || name.empty())
    return nullptr;

  tsuki::QualType record_qual_type(GetCanonicalQualType(type));

  tsuki::CXXRecordDecl *cxx_record_decl =
      record_qual_type->getAsCXXRecordDecl();

  if (cxx_record_decl == nullptr)
    return nullptr;

  tsuki::QualType method_qual_type(TsukiUtil::GetQualType(method_tsuki_type));

  tsuki::CXXMethodDecl *cxx_method_decl = nullptr;

  tsuki::DeclarationName decl_name(&getASTContext().Idents.get(name));

  const tsuki::FunctionType *function_type =
      llvm::dyn_cast<tsuki::FunctionType>(method_qual_type.getTypePtr());

  if (function_type == nullptr)
    return nullptr;

  const tsuki::FunctionProtoType *method_function_prototype(
      llvm::dyn_cast<tsuki::FunctionProtoType>(function_type));

  if (!method_function_prototype)
    return nullptr;

  unsigned int num_params = method_function_prototype->getNumParams();

  tsuki::CXXDestructorDecl *cxx_dtor_decl(nullptr);
  tsuki::CXXConstructorDecl *cxx_ctor_decl(nullptr);

  if (is_artificial)
    return nullptr; // skip everything artificial

  const tsuki::ExplicitSpecifier explicit_spec(
      nullptr /*expr*/, is_explicit ? tsuki::ExplicitSpecKind::ResolvedTrue
                                    : tsuki::ExplicitSpecKind::ResolvedFalse);

  if (name.starts_with("~")) {
    cxx_dtor_decl = tsuki::CXXDestructorDecl::CreateDeserialized(
        getASTContext(), GlobalDeclID());
    cxx_dtor_decl->setDeclContext(cxx_record_decl);
    cxx_dtor_decl->setDeclName(
        getASTContext().DeclarationNames.getCXXDestructorName(
            getASTContext().getCanonicalType(record_qual_type)));
    cxx_dtor_decl->setType(method_qual_type);
    cxx_dtor_decl->setImplicit(is_artificial);
    cxx_dtor_decl->setInlineSpecified(is_inline);
    cxx_dtor_decl->setConstexprKind(ConstexprSpecKind::Unspecified);
    cxx_method_decl = cxx_dtor_decl;
  } else if (decl_name == cxx_record_decl->getDeclName()) {
    cxx_ctor_decl = tsuki::CXXConstructorDecl::CreateDeserialized(
        getASTContext(), GlobalDeclID(), 0);
    cxx_ctor_decl->setDeclContext(cxx_record_decl);
    cxx_ctor_decl->setDeclName(
        getASTContext().DeclarationNames.getCXXConstructorName(
            getASTContext().getCanonicalType(record_qual_type)));
    cxx_ctor_decl->setType(method_qual_type);
    cxx_ctor_decl->setImplicit(is_artificial);
    cxx_ctor_decl->setInlineSpecified(is_inline);
    cxx_ctor_decl->setConstexprKind(ConstexprSpecKind::Unspecified);
    cxx_ctor_decl->setNumCtorInitializers(0);
    cxx_ctor_decl->setExplicitSpecifier(explicit_spec);
    cxx_method_decl = cxx_ctor_decl;
  } else {
    tsuki::StorageClass SC = is_static ? tsuki::SC_Static : tsuki::SC_None;
    tsuki::OverloadedOperatorKind op_kind = tsuki::NUM_OVERLOADED_OPERATORS;

    if (IsOperator(name, op_kind)) {
      if (op_kind != tsuki::NUM_OVERLOADED_OPERATORS) {
        // Check the number of operator parameters. Sometimes we have seen bad
        // DWARF that doesn't correctly describe operators and if we try to
        // create a method and add it to the class, tsuki will assert and
        // crash, so we need to make sure things are acceptable.
        const bool is_method = true;
        if (!TypeSystemTsuki::CheckOverloadedOperatorKindParameterCount(
                is_method, op_kind, num_params))
          return nullptr;
        cxx_method_decl = tsuki::CXXMethodDecl::CreateDeserialized(
            getASTContext(), GlobalDeclID());
        cxx_method_decl->setDeclContext(cxx_record_decl);
        cxx_method_decl->setDeclName(
            getASTContext().DeclarationNames.getCXXOperatorName(op_kind));
        cxx_method_decl->setType(method_qual_type);
        cxx_method_decl->setStorageClass(SC);
        cxx_method_decl->setInlineSpecified(is_inline);
        cxx_method_decl->setConstexprKind(ConstexprSpecKind::Unspecified);
      } else if (num_params == 0) {
        // Conversion operators don't take params...
        auto *cxx_conversion_decl =
            tsuki::CXXConversionDecl::CreateDeserialized(getASTContext(),
                                                         GlobalDeclID());
        cxx_conversion_decl->setDeclContext(cxx_record_decl);
        cxx_conversion_decl->setDeclName(
            getASTContext().DeclarationNames.getCXXConversionFunctionName(
                getASTContext().getCanonicalType(
                    function_type->getReturnType())));
        cxx_conversion_decl->setType(method_qual_type);
        cxx_conversion_decl->setInlineSpecified(is_inline);
        cxx_conversion_decl->setExplicitSpecifier(explicit_spec);
        cxx_conversion_decl->setConstexprKind(ConstexprSpecKind::Unspecified);
        cxx_method_decl = cxx_conversion_decl;
      }
    }

    if (cxx_method_decl == nullptr) {
      cxx_method_decl = tsuki::CXXMethodDecl::CreateDeserialized(
          getASTContext(), GlobalDeclID());
      cxx_method_decl->setDeclContext(cxx_record_decl);
      cxx_method_decl->setDeclName(decl_name);
      cxx_method_decl->setType(method_qual_type);
      cxx_method_decl->setInlineSpecified(is_inline);
      cxx_method_decl->setStorageClass(SC);
      cxx_method_decl->setConstexprKind(ConstexprSpecKind::Unspecified);
    }
  }
  SetMemberOwningModule(cxx_method_decl, cxx_record_decl);

  cxx_method_decl->setAccess(AS_public);
  cxx_method_decl->setVirtualAsWritten(is_virtual);

  if (is_attr_used)
    cxx_method_decl->addAttr(tsuki::UsedAttr::CreateImplicit(getASTContext()));

  if (!asm_label.empty())
    cxx_method_decl->addAttr(
        tsuki::AsmLabelAttr::CreateImplicit(getASTContext(), asm_label));

  // Parameters on member function declarations in DWARF generally don't
  // have names, so we omit them when creating the ParmVarDecls.
  cxx_method_decl->setParams(CreateParameterDeclarations(
      cxx_method_decl, *method_function_prototype, /*parameter_names=*/{}));

  cxx_record_decl->addDecl(cxx_method_decl);

  // Sometimes the debug info will mention a constructor (default/copy/move),
  // destructor, or assignment operator (copy/move) but there won't be any
  // version of this in the code. So we check if the function was artificially
  // generated and if it is trivial and this lets the compiler/backend know
  // that it can inline the IR for these when it needs to and we can avoid a
  // "missing function" error when running expressions.

  if (is_artificial) {
    if (cxx_ctor_decl && ((cxx_ctor_decl->isDefaultConstructor() &&
                           cxx_record_decl->hasTrivialDefaultConstructor()) ||
                          (cxx_ctor_decl->isCopyConstructor() &&
                           cxx_record_decl->hasTrivialCopyConstructor()) ||
                          (cxx_ctor_decl->isMoveConstructor() &&
                           cxx_record_decl->hasTrivialMoveConstructor()))) {
      cxx_ctor_decl->setDefaulted();
      cxx_ctor_decl->setTrivial(true);
    } else if (cxx_dtor_decl) {
      if (cxx_record_decl->hasTrivialDestructor()) {
        cxx_dtor_decl->setDefaulted();
        cxx_dtor_decl->setTrivial(true);
      }
    } else if ((cxx_method_decl->isCopyAssignmentOperator() &&
                cxx_record_decl->hasTrivialCopyAssignment()) ||
               (cxx_method_decl->isMoveAssignmentOperator() &&
                cxx_record_decl->hasTrivialMoveAssignment())) {
      cxx_method_decl->setDefaulted();
      cxx_method_decl->setTrivial(true);
    }
  }

  VerifyDecl(cxx_method_decl);

  return cxx_method_decl;
}

void TypeSystemTsuki::AddMethodOverridesForCXXRecordType(
    lldb::opaque_compiler_type_t type) {
  if (auto *record = GetAsCXXRecordDecl(type))
    for (auto *method : record->methods())
      addOverridesForMethod(method);
}

#pragma mark C++ Base Classes

std::unique_ptr<tsuki::CXXBaseSpecifier>
TypeSystemTsuki::CreateBaseClassSpecifier(lldb::opaque_compiler_type_t type,
                                          AccessType access, bool is_virtual,
                                          bool base_of_class) {
  if (!type)
    return nullptr;

  return std::make_unique<tsuki::CXXBaseSpecifier>(
      tsuki::SourceRange(), is_virtual, base_of_class,
      TypeSystemTsuki::ConvertAccessTypeToAccessSpecifier(access),
      getASTContext().getTrivialTypeSourceInfo(GetQualType(type)),
      tsuki::SourceLocation());
}

bool TypeSystemTsuki::TransferBaseClasses(
    lldb::opaque_compiler_type_t type,
    std::vector<std::unique_ptr<tsuki::CXXBaseSpecifier>> bases) {
  if (!type)
    return false;
  tsuki::CXXRecordDecl *cxx_record_decl = GetAsCXXRecordDecl(type);
  if (!cxx_record_decl)
    return false;
  std::vector<tsuki::CXXBaseSpecifier *> raw_bases;
  raw_bases.reserve(bases.size());

  // Tsuki will make a copy of them, so it's ok that we pass pointers that we're
  // about to destroy.
  for (auto &b : bases)
    raw_bases.push_back(b.get());
  cxx_record_decl->setBases(raw_bases.data(), raw_bases.size());
  return true;
}

bool TypeSystemTsuki::SetObjCSuperClass(
    const CompilerType &type, const CompilerType &superclass_tsuki_type) {
  auto ast = type.GetTypeSystem<TypeSystemTsuki>();
  if (!ast)
    return false;
  tsuki::ASTContext &tsuki_ast = ast->getASTContext();

  if (type && superclass_tsuki_type.IsValid() &&
      superclass_tsuki_type.GetTypeSystem() == type.GetTypeSystem()) {
    tsuki::ObjCInterfaceDecl *class_interface_decl =
        GetAsObjCInterfaceDecl(type);
    tsuki::ObjCInterfaceDecl *super_interface_decl =
        GetAsObjCInterfaceDecl(superclass_tsuki_type);
    if (class_interface_decl && super_interface_decl) {
      class_interface_decl->setSuperClass(tsuki_ast.getTrivialTypeSourceInfo(
          tsuki_ast.getObjCInterfaceType(super_interface_decl)));
      return true;
    }
  }
  return false;
}

bool TypeSystemTsuki::AddObjCClassProperty(
    const CompilerType &type, const char *property_name,
    const CompilerType &property_tsuki_type, tsuki::ObjCIvarDecl *ivar_decl,
    const char *property_setter_name, const char *property_getter_name,
    uint32_t property_attributes, TsukiASTMetadata metadata) {
  if (!type || !property_tsuki_type.IsValid() || property_name == nullptr ||
      property_name[0] == '\0')
    return false;
  auto ast = type.GetTypeSystem<TypeSystemTsuki>();
  if (!ast)
    return false;
  tsuki::ASTContext &tsuki_ast = ast->getASTContext();

  tsuki::ObjCInterfaceDecl *class_interface_decl = GetAsObjCInterfaceDecl(type);
  if (!class_interface_decl)
    return false;

  CompilerType property_tsuki_type_to_access;

  if (property_tsuki_type.IsValid())
    property_tsuki_type_to_access = property_tsuki_type;
  else if (ivar_decl)
    property_tsuki_type_to_access = ast->GetType(ivar_decl->getType());

  if (!class_interface_decl || !property_tsuki_type_to_access.IsValid())
    return false;

  tsuki::TypeSourceInfo *prop_type_source;
  if (ivar_decl)
    prop_type_source = tsuki_ast.getTrivialTypeSourceInfo(ivar_decl->getType());
  else
    prop_type_source = tsuki_ast.getTrivialTypeSourceInfo(
        TsukiUtil::GetQualType(property_tsuki_type));

  tsuki::ObjCPropertyDecl *property_decl =
      tsuki::ObjCPropertyDecl::CreateDeserialized(tsuki_ast, GlobalDeclID());
  property_decl->setDeclContext(class_interface_decl);
  property_decl->setDeclName(&tsuki_ast.Idents.get(property_name));
  property_decl->setType(ivar_decl
                             ? ivar_decl->getType()
                             : TsukiUtil::GetQualType(property_tsuki_type),
                         prop_type_source);
  SetMemberOwningModule(property_decl, class_interface_decl);

  if (!property_decl)
    return false;

  ast->SetMetadata(property_decl, metadata);

  class_interface_decl->addDecl(property_decl);

  tsuki::Selector setter_sel, getter_sel;

  if (property_setter_name) {
    std::string property_setter_no_colon(property_setter_name,
                                         strlen(property_setter_name) - 1);
    const tsuki::IdentifierInfo *setter_ident =
        &tsuki_ast.Idents.get(property_setter_no_colon);
    setter_sel = tsuki_ast.Selectors.getSelector(1, &setter_ident);
  } else if (!(property_attributes & DW_APPLE_PROPERTY_readonly)) {
    std::string setter_sel_string("set");
    setter_sel_string.push_back(::toupper(property_name[0]));
    setter_sel_string.append(&property_name[1]);
    const tsuki::IdentifierInfo *setter_ident =
        &tsuki_ast.Idents.get(setter_sel_string);
    setter_sel = tsuki_ast.Selectors.getSelector(1, &setter_ident);
  }
  property_decl->setSetterName(setter_sel);
  property_decl->setPropertyAttributes(ObjCPropertyAttribute::kind_setter);

  if (property_getter_name != nullptr) {
    const tsuki::IdentifierInfo *getter_ident =
        &tsuki_ast.Idents.get(property_getter_name);
    getter_sel = tsuki_ast.Selectors.getSelector(0, &getter_ident);
  } else {
    const tsuki::IdentifierInfo *getter_ident =
        &tsuki_ast.Idents.get(property_name);
    getter_sel = tsuki_ast.Selectors.getSelector(0, &getter_ident);
  }
  property_decl->setGetterName(getter_sel);
  property_decl->setPropertyAttributes(ObjCPropertyAttribute::kind_getter);

  if (ivar_decl)
    property_decl->setPropertyIvarDecl(ivar_decl);

  if (property_attributes & DW_APPLE_PROPERTY_readonly)
    property_decl->setPropertyAttributes(ObjCPropertyAttribute::kind_readonly);
  if (property_attributes & DW_APPLE_PROPERTY_readwrite)
    property_decl->setPropertyAttributes(ObjCPropertyAttribute::kind_readwrite);
  if (property_attributes & DW_APPLE_PROPERTY_assign)
    property_decl->setPropertyAttributes(ObjCPropertyAttribute::kind_assign);
  if (property_attributes & DW_APPLE_PROPERTY_retain)
    property_decl->setPropertyAttributes(ObjCPropertyAttribute::kind_retain);
  if (property_attributes & DW_APPLE_PROPERTY_copy)
    property_decl->setPropertyAttributes(ObjCPropertyAttribute::kind_copy);
  if (property_attributes & DW_APPLE_PROPERTY_nonatomic)
    property_decl->setPropertyAttributes(ObjCPropertyAttribute::kind_nonatomic);
  if (property_attributes & ObjCPropertyAttribute::kind_nullability)
    property_decl->setPropertyAttributes(
        ObjCPropertyAttribute::kind_nullability);
  if (property_attributes & ObjCPropertyAttribute::kind_null_resettable)
    property_decl->setPropertyAttributes(
        ObjCPropertyAttribute::kind_null_resettable);
  if (property_attributes & ObjCPropertyAttribute::kind_class)
    property_decl->setPropertyAttributes(ObjCPropertyAttribute::kind_class);

  const bool isInstance =
      (property_attributes & ObjCPropertyAttribute::kind_class) == 0;

  tsuki::ObjCMethodDecl *getter = nullptr;
  if (!getter_sel.isNull())
    getter = isInstance ? class_interface_decl->lookupInstanceMethod(getter_sel)
                        : class_interface_decl->lookupClassMethod(getter_sel);
  if (!getter_sel.isNull() && !getter) {
    const bool isVariadic = false;
    const bool isPropertyAccessor = true;
    const bool isSynthesizedAccessorStub = false;
    const bool isImplicitlyDeclared = true;
    const bool isDefined = false;
    const tsuki::ObjCImplementationControl impControl =
        tsuki::ObjCImplementationControl::None;
    const bool HasRelatedResultType = false;

    getter =
        tsuki::ObjCMethodDecl::CreateDeserialized(tsuki_ast, GlobalDeclID());
    getter->setDeclName(getter_sel);
    getter->setReturnType(TsukiUtil::GetQualType(property_tsuki_type_to_access));
    getter->setDeclContext(class_interface_decl);
    getter->setInstanceMethod(isInstance);
    getter->setVariadic(isVariadic);
    getter->setPropertyAccessor(isPropertyAccessor);
    getter->setSynthesizedAccessorStub(isSynthesizedAccessorStub);
    getter->setImplicit(isImplicitlyDeclared);
    getter->setDefined(isDefined);
    getter->setDeclImplementation(impControl);
    getter->setRelatedResultType(HasRelatedResultType);
    SetMemberOwningModule(getter, class_interface_decl);

    if (getter) {
      ast->SetMetadata(getter, metadata);

      getter->setMethodParams(tsuki_ast, llvm::ArrayRef<tsuki::ParmVarDecl *>(),
                              llvm::ArrayRef<tsuki::SourceLocation>());
      class_interface_decl->addDecl(getter);
    }
  }
  if (getter) {
    getter->setPropertyAccessor(true);
    property_decl->setGetterMethodDecl(getter);
  }

  tsuki::ObjCMethodDecl *setter = nullptr;
    setter = isInstance ? class_interface_decl->lookupInstanceMethod(setter_sel)
                        : class_interface_decl->lookupClassMethod(setter_sel);
  if (!setter_sel.isNull() && !setter) {
    tsuki::QualType result_type = tsuki_ast.VoidTy;
    const bool isVariadic = false;
    const bool isPropertyAccessor = true;
    const bool isSynthesizedAccessorStub = false;
    const bool isImplicitlyDeclared = true;
    const bool isDefined = false;
    const tsuki::ObjCImplementationControl impControl =
        tsuki::ObjCImplementationControl::None;
    const bool HasRelatedResultType = false;

    setter =
        tsuki::ObjCMethodDecl::CreateDeserialized(tsuki_ast, GlobalDeclID());
    setter->setDeclName(setter_sel);
    setter->setReturnType(result_type);
    setter->setDeclContext(class_interface_decl);
    setter->setInstanceMethod(isInstance);
    setter->setVariadic(isVariadic);
    setter->setPropertyAccessor(isPropertyAccessor);
    setter->setSynthesizedAccessorStub(isSynthesizedAccessorStub);
    setter->setImplicit(isImplicitlyDeclared);
    setter->setDefined(isDefined);
    setter->setDeclImplementation(impControl);
    setter->setRelatedResultType(HasRelatedResultType);
    SetMemberOwningModule(setter, class_interface_decl);

    if (setter) {
      ast->SetMetadata(setter, metadata);

      llvm::SmallVector<tsuki::ParmVarDecl *, 1> params;
      params.push_back(tsuki::ParmVarDecl::Create(
          tsuki_ast, setter, tsuki::SourceLocation(), tsuki::SourceLocation(),
          nullptr, // anonymous
          TsukiUtil::GetQualType(property_tsuki_type_to_access), nullptr,
          tsuki::SC_Auto, nullptr));

      setter->setMethodParams(tsuki_ast,
                              llvm::ArrayRef<tsuki::ParmVarDecl *>(params),
                              llvm::ArrayRef<tsuki::SourceLocation>());

      class_interface_decl->addDecl(setter);
    }
  }
  if (setter) {
    setter->setPropertyAccessor(true);
    property_decl->setSetterMethodDecl(setter);
  }

  return true;
}

tsuki::ObjCMethodDecl *TypeSystemTsuki::AddMethodToObjCObjectType(
    const CompilerType &type,
    const char *name, // the full symbol name as seen in the symbol table
                      // (lldb::opaque_compiler_type_t type, "-[NString
                      // stringWithCString:]")
    const CompilerType &method_tsuki_type, bool is_artificial, bool is_variadic,
    bool is_objc_direct_call) {
  if (!type || !method_tsuki_type.IsValid())
    return nullptr;

  tsuki::ObjCInterfaceDecl *class_interface_decl = GetAsObjCInterfaceDecl(type);

  if (class_interface_decl == nullptr)
    return nullptr;
  auto lldb_ast = type.GetTypeSystem<TypeSystemTsuki>();
  if (lldb_ast == nullptr)
    return nullptr;
  tsuki::ASTContext &ast = lldb_ast->getASTContext();

  const char *selector_start = ::strchr(name, ' ');
  if (selector_start == nullptr)
    return nullptr;

  selector_start++;
  llvm::SmallVector<const tsuki::IdentifierInfo *, 12> selector_idents;

  size_t len = 0;
  const char *start;

  unsigned num_selectors_with_args = 0;
  for (start = selector_start; start && *start != '\0' && *start != ']';
       start += len) {
    len = ::strcspn(start, ":]");
    bool has_arg = (start[len] == ':');
    if (has_arg)
      ++num_selectors_with_args;
    selector_idents.push_back(&ast.Idents.get(llvm::StringRef(start, len)));
    if (has_arg)
      len += 1;
  }

  if (selector_idents.size() == 0)
    return nullptr;

  tsuki::Selector method_selector = ast.Selectors.getSelector(
      num_selectors_with_args ? selector_idents.size() : 0,
      selector_idents.data());

  tsuki::QualType method_qual_type(TsukiUtil::GetQualType(method_tsuki_type));

  // Populate the method decl with parameter decls
  const tsuki::Type *method_type(method_qual_type.getTypePtr());

  if (method_type == nullptr)
    return nullptr;

  const tsuki::FunctionProtoType *method_function_prototype(
      llvm::dyn_cast<tsuki::FunctionProtoType>(method_type));

  if (!method_function_prototype)
    return nullptr;

  const bool isInstance = (name[0] == '-');
  const bool isVariadic = is_variadic;
  const bool isPropertyAccessor = false;
  const bool isSynthesizedAccessorStub = false;
  /// Force this to true because we don't have source locations.
  const bool isImplicitlyDeclared = true;
  const bool isDefined = false;
  const tsuki::ObjCImplementationControl impControl =
      tsuki::ObjCImplementationControl::None;
  const bool HasRelatedResultType = false;

  const unsigned num_args = method_function_prototype->getNumParams();

  if (num_args != num_selectors_with_args)
    return nullptr; // some debug information is corrupt.  We are not going to
                    // deal with it.

  auto *objc_method_decl =
      tsuki::ObjCMethodDecl::CreateDeserialized(ast, GlobalDeclID());
  objc_method_decl->setDeclName(method_selector);
  objc_method_decl->setReturnType(method_function_prototype->getReturnType());
  objc_method_decl->setDeclContext(
      lldb_ast->GetDeclContextForType(TsukiUtil::GetQualType(type)));
  objc_method_decl->setInstanceMethod(isInstance);
  objc_method_decl->setVariadic(isVariadic);
  objc_method_decl->setPropertyAccessor(isPropertyAccessor);
  objc_method_decl->setSynthesizedAccessorStub(isSynthesizedAccessorStub);
  objc_method_decl->setImplicit(isImplicitlyDeclared);
  objc_method_decl->setDefined(isDefined);
  objc_method_decl->setDeclImplementation(impControl);
  objc_method_decl->setRelatedResultType(HasRelatedResultType);
  SetMemberOwningModule(objc_method_decl, class_interface_decl);

  if (objc_method_decl == nullptr)
    return nullptr;

  if (num_args > 0) {
    llvm::SmallVector<tsuki::ParmVarDecl *, 12> params;

    for (unsigned param_index = 0; param_index < num_args; ++param_index) {
      params.push_back(tsuki::ParmVarDecl::Create(
          ast, objc_method_decl, tsuki::SourceLocation(),
          tsuki::SourceLocation(),
          nullptr, // anonymous
          method_function_prototype->getParamType(param_index), nullptr,
          tsuki::SC_Auto, nullptr));
    }

    objc_method_decl->setMethodParams(
        ast, llvm::ArrayRef<tsuki::ParmVarDecl *>(params),
        llvm::ArrayRef<tsuki::SourceLocation>());
  }

  if (is_objc_direct_call) {
    // Add a the objc_direct attribute to the declaration we generate that
    // we generate a direct method call for this ObjCMethodDecl.
    objc_method_decl->addAttr(
        tsuki::ObjCDirectAttr::CreateImplicit(ast, SourceLocation()));
    // Usually Sema is creating implicit parameters (e.g., self) when it
    // parses the method. We don't have a parsing Sema when we build our own
    // AST here so we manually need to create these implicit parameters to
    // make the direct call code generation happy.
    objc_method_decl->createImplicitParams(ast, class_interface_decl);
  }

  class_interface_decl->addDecl(objc_method_decl);

  VerifyDecl(objc_method_decl);

  return objc_method_decl;
}

bool TypeSystemTsuki::SetHasExternalStorage(lldb::opaque_compiler_type_t type,
                                            bool has_extern) {
  if (!type)
    return false;

  tsuki::QualType qual_type(RemoveWrappingTypes(GetCanonicalQualType(type)));

  const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
  switch (type_class) {
  case tsuki::Type::Record: {
    tsuki::CXXRecordDecl *cxx_record_decl = qual_type->getAsCXXRecordDecl();
    if (cxx_record_decl) {
      cxx_record_decl->setHasExternalLexicalStorage(has_extern);
      cxx_record_decl->setHasExternalVisibleStorage(has_extern);
      return true;
    }
  } break;

  case tsuki::Type::Enum: {
    tsuki::EnumDecl *enum_decl =
        llvm::cast<tsuki::EnumType>(qual_type)->getDecl();
    if (enum_decl) {
      enum_decl->setHasExternalLexicalStorage(has_extern);
      enum_decl->setHasExternalVisibleStorage(has_extern);
      return true;
    }
  } break;

  case tsuki::Type::ObjCObject:
  case tsuki::Type::ObjCInterface: {
    const tsuki::ObjCObjectType *objc_class_type =
        llvm::dyn_cast<tsuki::ObjCObjectType>(qual_type.getTypePtr());
    assert(objc_class_type);
    if (objc_class_type) {
      tsuki::ObjCInterfaceDecl *class_interface_decl =
          objc_class_type->getInterface();

      if (class_interface_decl) {
        class_interface_decl->setHasExternalLexicalStorage(has_extern);
        class_interface_decl->setHasExternalVisibleStorage(has_extern);
        return true;
      }
    }
  } break;

  default:
    break;
  }
  return false;
}

#pragma mark TagDecl

bool TypeSystemTsuki::StartTagDeclarationDefinition(const CompilerType &type) {
  tsuki::QualType qual_type(TsukiUtil::GetQualType(type));
  if (!qual_type.isNull()) {
    const tsuki::TagType *tag_type = qual_type->getAs<tsuki::TagType>();
    if (tag_type) {
      tsuki::TagDecl *tag_decl = tag_type->getDecl();
      if (tag_decl) {
        tag_decl->startDefinition();
        return true;
      }
    }

    const tsuki::ObjCObjectType *object_type =
        qual_type->getAs<tsuki::ObjCObjectType>();
    if (object_type) {
      tsuki::ObjCInterfaceDecl *interface_decl = object_type->getInterface();
      if (interface_decl) {
        interface_decl->startDefinition();
        return true;
      }
    }
  }
  return false;
}

bool TypeSystemTsuki::CompleteTagDeclarationDefinition(
    const CompilerType &type) {
  tsuki::QualType qual_type(TsukiUtil::GetQualType(type));
  if (qual_type.isNull())
    return false;

  auto lldb_ast = type.GetTypeSystem<TypeSystemTsuki>();
  if (lldb_ast == nullptr)
    return false;

  // Make sure we use the same methodology as
  // TypeSystemTsuki::StartTagDeclarationDefinition() as to how we start/end
  // the definition.
  const tsuki::TagType *tag_type = qual_type->getAs<tsuki::TagType>();
  if (tag_type) {
    tsuki::TagDecl *tag_decl = tag_type->getDecl()->getDefinitionOrSelf();

    if (auto *cxx_record_decl = llvm::dyn_cast<CXXRecordDecl>(tag_decl)) {
      // If we have a move constructor declared but no copy constructor we
      // need to explicitly mark it as deleted. Usually Sema would do this for
      // us in Sema::DeclareImplicitCopyConstructor but we don't have a Sema
      // when building an AST from debug information.
      // See also:
      // C++11 [class.copy]p7, p18:
      //  If the class definition declares a move constructor or move assignment
      //  operator, an implicitly declared copy constructor or copy assignment
      //  operator is defined as deleted.
      if (cxx_record_decl->hasUserDeclaredMoveConstructor() ||
          cxx_record_decl->hasUserDeclaredMoveAssignment()) {
        if (cxx_record_decl->needsImplicitCopyConstructor())
          cxx_record_decl->setImplicitCopyConstructorIsDeleted();
        if (cxx_record_decl->needsImplicitCopyAssignment())
          cxx_record_decl->setImplicitCopyAssignmentIsDeleted();
      }

      if (!cxx_record_decl->isCompleteDefinition())
        cxx_record_decl->completeDefinition();
      cxx_record_decl->setHasLoadedFieldsFromExternalStorage(true);
      cxx_record_decl->setHasExternalLexicalStorage(false);
      cxx_record_decl->setHasExternalVisibleStorage(false);
      return true;
    }
  }

  const tsuki::EnumType *enutype = qual_type->getAs<tsuki::EnumType>();

  if (!enutype)
    return false;
  tsuki::EnumDecl *enum_decl = enutype->getDecl()->getDefinitionOrSelf();

  if (enum_decl->isCompleteDefinition())
    return true;

  QualType integer_type(enum_decl->getIntegerType());
  if (!integer_type.isNull()) {
    tsuki::ASTContext &ast = lldb_ast->getASTContext();

    unsigned NumNegativeBits = 0;
    unsigned NumPositiveBits = 0;
    ast.computeEnumBits(enum_decl->enumerators(), NumNegativeBits,
                        NumPositiveBits);

    tsuki::QualType BestPromotionType;
    tsuki::QualType BestType;
    ast.computeBestEnumTypes(/*IsPacked=*/false, NumNegativeBits,
                             NumPositiveBits, BestType, BestPromotionType);

    enum_decl->completeDefinition(enum_decl->getIntegerType(),
                                  BestPromotionType, NumPositiveBits,
                                  NumNegativeBits);
  }
  return true;
}

tsuki::EnumConstantDecl *TypeSystemTsuki::AddEnumerationValueToEnumerationType(
    const CompilerType &enum_type, const Declaration &decl, const char *name,
    const llvm::APSInt &value) {

  if (!enum_type || ConstString(name).IsEmpty())
    return nullptr;

  lldbassert(enum_type.GetTypeSystem().GetSharedPointer().get() ==
             static_cast<TypeSystem *>(this));

  lldb::opaque_compiler_type_t enum_opaque_compiler_type =
      enum_type.GetOpaqueQualType();

  if (!enum_opaque_compiler_type)
    return nullptr;

  tsuki::QualType enum_qual_type(
      GetCanonicalQualType(enum_opaque_compiler_type));

  const tsuki::Type *tsuki_type = enum_qual_type.getTypePtr();

  if (!tsuki_type)
    return nullptr;

  const tsuki::EnumType *enutype = llvm::dyn_cast<tsuki::EnumType>(tsuki_type);

  if (!enutype)
    return nullptr;

  tsuki::EnumConstantDecl *enumerator_decl =
      tsuki::EnumConstantDecl::CreateDeserialized(getASTContext(),
                                                  GlobalDeclID());
  tsuki::EnumDecl *enum_decl = enutype->getDecl()->getDefinitionOrSelf();
  enumerator_decl->setDeclContext(enum_decl);
  if (name && name[0])
    enumerator_decl->setDeclName(&getASTContext().Idents.get(name));
  enumerator_decl->setType(tsuki::QualType(enutype, 0));
  enumerator_decl->setInitVal(getASTContext(), value);
  enumerator_decl->setAccess(AS_public);
  SetMemberOwningModule(enumerator_decl, enum_decl);

  if (!enum_decl)
    return nullptr;

  enum_decl->addDecl(enumerator_decl);

  VerifyDecl(enumerator_decl);
  return enumerator_decl;
}

tsuki::EnumConstantDecl *TypeSystemTsuki::AddEnumerationValueToEnumerationType(
    const CompilerType &enum_type, const Declaration &decl, const char *name,
    uint64_t enum_value, uint32_t enum_value_bit_size) {
  assert(enum_type.IsEnumerationType());
  llvm::APSInt value(enum_value_bit_size,
                     !enum_type.IsEnumerationIntegerTypeSigned());
  value = enum_value;

  return AddEnumerationValueToEnumerationType(enum_type, decl, name, value);
}

CompilerType TypeSystemTsuki::GetEnumerationIntegerType(CompilerType type) {
  tsuki::QualType qt(TsukiUtil::GetQualType(type));
  const tsuki::Type *tsuki_type = qt.getTypePtrOrNull();
  const auto *enum_type = llvm::dyn_cast_or_null<tsuki::EnumType>(tsuki_type);
  if (!enum_type)
    return CompilerType();

  return GetType(enum_type->getDecl()->getDefinitionOrSelf()->getIntegerType());
}

CompilerType
TypeSystemTsuki::CreateMemberPointerType(const CompilerType &type,
                                         const CompilerType &pointee_type) {
  if (type && pointee_type.IsValid() &&
      type.GetTypeSystem() == pointee_type.GetTypeSystem()) {
    auto ast = type.GetTypeSystem<TypeSystemTsuki>();
    if (!ast)
      return CompilerType();
    return ast->GetType(ast->getASTContext().getMemberPointerType(
        TsukiUtil::GetQualType(pointee_type),
        /*Qualifier=*/std::nullopt,
        TsukiUtil::GetQualType(type)->getAsCXXRecordDecl()));
  }
  return CompilerType();
}

// Dumping types
#define DEPTH_INCREMENT 2

#ifndef NDEBUG
LLVM_DUMP_METHOD void
TypeSystemTsuki::dump(lldb::opaque_compiler_type_t type) const {
  if (!type)
    return;
  tsuki::QualType qual_type(GetQualType(type));
  qual_type.dump();
}
#endif

namespace {
struct ScopedASTColor {
  ScopedASTColor(tsuki::ASTContext &ast, bool show_colors)
      : ast(ast),
        old_show_colors(
            ast.getDiagnostics().getDiagnosticOptions().getShowColors()) {
    ast.getDiagnostics().getDiagnosticOptions().setShowColors(
        show_colors ? tsuki::ShowColorsKind::On : tsuki::ShowColorsKind::Off);
  }

  ~ScopedASTColor() {
    ast.getDiagnostics().getDiagnosticOptions().setShowColors(old_show_colors);
  }

  tsuki::ASTContext &ast;
  const tsuki::ShowColorsKind old_show_colors;
};
} // namespace

void TypeSystemTsuki::Dump(llvm::raw_ostream &output, llvm::StringRef filter,
                           bool show_color) {
  ScopedASTColor colored(getASTContext(), show_color);

  auto consumer =
      tsuki::CreateASTDumper(output, filter,
                             /*DumpDecls=*/true,
                             /*Deserialize=*/false,
                             /*DumpLookups=*/false,
                             /*DumpDeclTypes=*/false, tsuki::ADOF_Default);
  assert(consumer);
  assert(m_ast_up);
  consumer->HandleTranslationUnit(*m_ast_up);
}

void TypeSystemTsuki::DumpFromSymbolFile(Stream &s,
                                         llvm::StringRef symbol_name) {
  SymbolFile *symfile = GetSymbolFile();

  if (!symfile)
    return;

  lldb_private::TypeList type_list;
  symfile->GetTypes(nullptr, eTypeClassAny, type_list);
  size_t ntypes = type_list.GetSize();

  for (size_t i = 0; i < ntypes; ++i) {
    TypeSP type = type_list.GetTypeAtIndex(i);

    if (!symbol_name.empty())
      if (symbol_name != type->GetName().GetStringRef())
        continue;

    s << type->GetName() << "\n";

    CompilerType full_type = type->GetFullCompilerType();
    if (tsuki::TagDecl *tag_decl = GetAsTagDecl(full_type)) {
      tag_decl->dump(s.AsRawOstream());
      continue;
    }
    if (tsuki::TypedefNameDecl *typedef_decl = GetAsTypedefDecl(full_type)) {
      typedef_decl->dump(s.AsRawOstream());
      continue;
    }
    if (auto *objc_obj = llvm::dyn_cast<tsuki::ObjCObjectType>(
            TsukiUtil::GetQualType(full_type).getTypePtr())) {
      if (tsuki::ObjCInterfaceDecl *interface_decl = objc_obj->getInterface()) {
        interface_decl->dump(s.AsRawOstream());
        continue;
      }
    }
    GetCanonicalQualType(full_type.GetOpaqueQualType())
        .dump(s.AsRawOstream(), getASTContext());
  }
}

static bool DumpEnumValue(const tsuki::QualType &qual_type, Stream &s,
                          const DataExtractor &data, lldb::offset_t byte_offset,
                          size_t byte_size, uint32_t bitfield_bit_offset,
                          uint32_t bitfield_bit_size) {
  const tsuki::EnumType *enutype =
      llvm::cast<tsuki::EnumType>(qual_type.getTypePtr());
  const tsuki::EnumDecl *enum_decl = enutype->getDecl()->getDefinitionOrSelf();
  lldb::offset_t offset = byte_offset;
  bool qual_type_is_signed = qual_type->isSignedIntegerOrEnumerationType();
  const uint64_t enum_svalue =
      qual_type_is_signed
          ? data.GetMaxS64Bitfield(&offset, byte_size, bitfield_bit_size,
                                   bitfield_bit_offset)
          : data.GetMaxU64Bitfield(&offset, byte_size, bitfield_bit_size,
                                   bitfield_bit_offset);
  bool can_be_bitfield = true;
  uint64_t covered_bits = 0;
  int num_enumerators = 0;

  // Try to find an exact match for the value.
  // At the same time, we're applying a heuristic to determine whether we want
  // to print this enum as a bitfield. We're likely dealing with a bitfield if
  // every enumerator is either a one bit value or a superset of the previous
  // enumerators. Also 0 doesn't make sense when the enumerators are used as
  // flags.
  tsuki::EnumDecl::enumerator_range enumerators = enum_decl->enumerators();
  if (enumerators.empty())
    can_be_bitfield = false;
  else {
    for (auto *enumerator : enumerators) {
      llvm::APSInt init_val = enumerator->getInitVal();
      uint64_t val = qual_type_is_signed ? init_val.getSExtValue()
                                         : init_val.getZExtValue();
      if (qual_type_is_signed)
        val = llvm::SignExtend64(val, 8 * byte_size);
      if (llvm::popcount(val) != 1 && (val & ~covered_bits) != 0)
        can_be_bitfield = false;
      covered_bits |= val;
      ++num_enumerators;
      if (val == enum_svalue) {
        // Found an exact match, that's all we need to do.
        s.PutCString(enumerator->getNameAsString());
        return true;
      }
    }
  }

  // Unsigned values make more sense for flags.
  offset = byte_offset;
  const uint64_t enum_uvalue = data.GetMaxU64Bitfield(
      &offset, byte_size, bitfield_bit_size, bitfield_bit_offset);

  // No exact match, but we don't think this is a bitfield. Print the value as
  // decimal.
  if (!can_be_bitfield) {
    if (qual_type_is_signed)
      s.Printf("%" PRIi64, enum_svalue);
    else
      s.Printf("%" PRIu64, enum_uvalue);
    return true;
  }

  if (!enum_uvalue) {
    // This is a bitfield enum, but the value is 0 so we know it won't match
    // with any of the enumerators.
    s.Printf("0x%" PRIx64, enum_uvalue);
    return true;
  }

  uint64_t remaining_value = enum_uvalue;
  std::vector<std::pair<uint64_t, llvm::StringRef>> values;
  values.reserve(num_enumerators);
  for (auto *enumerator : enum_decl->enumerators())
    if (auto val = enumerator->getInitVal().getZExtValue())
      values.emplace_back(val, enumerator->getName());

  // Sort in reverse order of the number of the population count,  so that in
  // `enum {A, B, ALL = A|B }` we visit ALL first. Use a stable sort so that
  // A | C where A is declared before C is displayed in this order.
  llvm::stable_sort(values, [](const auto &a, const auto &b) {
    return llvm::popcount(a.first) > llvm::popcount(b.first);
  });

  for (const auto &val : values) {
    if ((remaining_value & val.first) != val.first)
      continue;
    remaining_value &= ~val.first;
    s.PutCString(val.second);
    if (remaining_value)
      s.PutCString(" | ");
  }

  // If there is a remainder that is not covered by the value, print it as
  // hex.
  if (remaining_value)
    s.Printf("0x%" PRIx64, remaining_value);

  return true;
}

bool TypeSystemTsuki::DumpTypeValue(
    lldb::opaque_compiler_type_t type, Stream &s, lldb::Format format,
    const lldb_private::DataExtractor &data, lldb::offset_t byte_offset,
    size_t byte_size, uint32_t bitfield_bit_size, uint32_t bitfield_bit_offset,
    ExecutionContextScope *exe_scope) {
  if (!type)
    return false;
  if (IsAggregateType(type)) {
    return false;
  } else {
    tsuki::QualType qual_type(GetQualType(type));

    switch (qual_type->getTypeClass()) {
    case tsuki::Type::Typedef: {
      tsuki::QualType typedef_qual_type =
          llvm::cast<tsuki::TypedefType>(qual_type)
              ->getDecl()
              ->getUnderlyingType();
      CompilerType typedef_tsuki_type = GetType(typedef_qual_type);
      if (format == eFormatDefault)
        format = typedef_tsuki_type.GetFormat();
      tsuki::TypeInfo typedef_type_info =
          getASTContext().getTypeInfo(typedef_qual_type);
      uint64_t typedef_byte_size = typedef_type_info.Width / 8;

      return typedef_tsuki_type.DumpTypeValue(
          &s,
          format,            // The format with which to display the element
          data,              // Data buffer containing all bytes for this type
          byte_offset,       // Offset into "data" where to grab value from
          typedef_byte_size, // Size of this type in bytes
          bitfield_bit_size, // Size in bits of a bitfield value, if zero don't
                             // treat as a bitfield
          bitfield_bit_offset, // Offset in bits of a bitfield value if
                               // bitfield_bit_size != 0
          exe_scope);
    } break;

    case tsuki::Type::Enum:
      // If our format is enum or default, show the enumeration value as its
      // enumeration string value, else just display it as requested.
      if ((format == eFormatEnum || format == eFormatDefault) &&
          GetCompleteType(type))
        return DumpEnumValue(qual_type, s, data, byte_offset, byte_size,
                             bitfield_bit_offset, bitfield_bit_size);
      // format was not enum, just fall through and dump the value as
      // requested....
      [[fallthrough]];

    default:
      // We are down to a scalar type that we just need to display.
      {
        uint32_t item_count = 1;
        // A few formats, we might need to modify our size and count for
        // depending
        // on how we are trying to display the value...
        switch (format) {
        default:
        case eFormatBoolean:
        case eFormatBinary:
        case eFormatComplex:
        case eFormatCString: // NULL terminated C strings
        case eFormatDecimal:
        case eFormatEnum:
        case eFormatHex:
        case eFormatHexUppercase:
        case eFormatFloat:
        case eFormatFloat128:
        case eFormatOctal:
        case eFormatOSType:
        case eFormatUnsigned:
        case eFormatPointer:
        case eFormatVectorOfChar:
        case eFormatVectorOfSInt8:
        case eFormatVectorOfUInt8:
        case eFormatVectorOfSInt16:
        case eFormatVectorOfUInt16:
        case eFormatVectorOfSInt32:
        case eFormatVectorOfUInt32:
        case eFormatVectorOfSInt64:
        case eFormatVectorOfUInt64:
        case eFormatVectorOfFloat32:
        case eFormatVectorOfFloat64:
        case eFormatVectorOfUInt128:
          break;

        case eFormatChar:
        case eFormatCharPrintable:
        case eFormatCharArray:
        case eFormatBytes:
        case eFormatUnicode8:
        case eFormatBytesWithASCII:
          item_count = byte_size;
          byte_size = 1;
          break;

        case eFormatUnicode16:
          item_count = byte_size / 2;
          byte_size = 2;
          break;

        case eFormatUnicode32:
          item_count = byte_size / 4;
          byte_size = 4;
          break;
        }
        return DumpDataExtractor(data, &s, byte_offset, format, byte_size,
                                 item_count, UINT32_MAX, LLDB_INVALID_ADDRESS,
                                 bitfield_bit_size, bitfield_bit_offset,
                                 exe_scope);
      }
      break;
    }
  }
  return false;
}

void TypeSystemTsuki::DumpTypeDescription(lldb::opaque_compiler_type_t type,
                                          lldb::DescriptionLevel level) {
  StreamFile s(stdout, false);
  DumpTypeDescription(type, s, level);

  CompilerType ct(weak_from_this(), type);
  const tsuki::Type *tsuki_type = TsukiUtil::GetQualType(ct).getTypePtr();
  if (std::optional<TsukiASTMetadata> metadata = GetMetadata(tsuki_type)) {
    metadata->Dump(&s);
  }
}

void TypeSystemTsuki::DumpTypeDescription(lldb::opaque_compiler_type_t type,
                                          Stream &s,
                                          lldb::DescriptionLevel level) {
  if (type) {
    tsuki::QualType qual_type =
        RemoveWrappingTypes(GetQualType(type), {tsuki::Type::Typedef});

    llvm::SmallVector<char, 1024> buf;
    llvm::raw_svector_ostream llvm_ostrm(buf);

    const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
    switch (type_class) {
    case tsuki::Type::ObjCObject:
    case tsuki::Type::ObjCInterface: {
      GetCompleteType(type);

      auto *objc_class_type =
          llvm::dyn_cast<tsuki::ObjCObjectType>(qual_type.getTypePtr());
      assert(objc_class_type);
      if (!objc_class_type)
        break;
      tsuki::ObjCInterfaceDecl *class_interface_decl =
            objc_class_type->getInterface();
      if (!class_interface_decl)
        break;
      if (level == eDescriptionLevelVerbose)
        class_interface_decl->dump(llvm_ostrm);
      else
        class_interface_decl->print(llvm_ostrm,
                                    getASTContext().getPrintingPolicy(),
                                    s.GetIndentLevel());
    } break;

    case tsuki::Type::Typedef: {
      auto *typedef_type = qual_type->getAs<tsuki::TypedefType>();
      if (!typedef_type)
        break;
      const tsuki::TypedefNameDecl *typedef_decl = typedef_type->getDecl();
      if (level == eDescriptionLevelVerbose)
        typedef_decl->dump(llvm_ostrm);
      else {
        std::string tsuki_typedef_name(GetTypeNameForDecl(typedef_decl));
        if (!tsuki_typedef_name.empty()) {
          s.PutCString("typedef ");
          s.PutCString(tsuki_typedef_name);
        }
      }
    } break;

    case tsuki::Type::Record: {
      GetCompleteType(type);

      auto *record_type = llvm::cast<tsuki::RecordType>(qual_type.getTypePtr());
      const tsuki::RecordDecl *record_decl = record_type->getDecl();
      if (level == eDescriptionLevelVerbose)
        record_decl->dump(llvm_ostrm);
      else {
        record_decl->print(llvm_ostrm, getASTContext().getPrintingPolicy(),
                           s.GetIndentLevel());
      }
    } break;

    default: {
      if (auto *tag_type =
              llvm::dyn_cast<tsuki::TagType>(qual_type.getTypePtr())) {
        if (tsuki::TagDecl *tag_decl = tag_type->getDecl()) {
          if (level == eDescriptionLevelVerbose)
            tag_decl->dump(llvm_ostrm);
          else
            tag_decl->print(llvm_ostrm, 0);
        }
      } else {
        if (level == eDescriptionLevelVerbose)
          qual_type->dump(llvm_ostrm, getASTContext());
        else {
          std::string tsuki_type_name(qual_type.getAsString());
          if (!tsuki_type_name.empty())
            s.PutCString(tsuki_type_name);
        }
      }
    }
    }

    if (buf.size() > 0) {
      s.Write(buf.data(), buf.size());
    }
}
}

void TypeSystemTsuki::DumpTypeName(const CompilerType &type) {
  if (TsukiUtil::IsTsukiType(type)) {
    tsuki::QualType qual_type(
        TsukiUtil::GetCanonicalQualType(TsukiUtil::RemoveFastQualifiers(type)));

    const tsuki::Type::TypeClass type_class = qual_type->getTypeClass();
    switch (type_class) {
    case tsuki::Type::Record: {
      const tsuki::CXXRecordDecl *cxx_record_decl =
          qual_type->getAsCXXRecordDecl();
      if (cxx_record_decl)
        printf("class %s", cxx_record_decl->getName().str().c_str());
    } break;

    case tsuki::Type::Enum: {
      tsuki::EnumDecl *enum_decl =
          llvm::cast<tsuki::EnumType>(qual_type)->getDecl();
      if (enum_decl) {
        printf("enum %s", enum_decl->getName().str().c_str());
      }
    } break;

    case tsuki::Type::ObjCObject:
    case tsuki::Type::ObjCInterface: {
      const tsuki::ObjCObjectType *objc_class_type =
          llvm::dyn_cast<tsuki::ObjCObjectType>(qual_type);
      if (objc_class_type) {
        tsuki::ObjCInterfaceDecl *class_interface_decl =
            objc_class_type->getInterface();
        // We currently can't complete objective C types through the newly
        // added ASTContext because it only supports TagDecl objects right
        // now...
        if (class_interface_decl)
          printf("@class %s", class_interface_decl->getName().str().c_str());
      }
    } break;

    case tsuki::Type::Typedef:
      printf("typedef %s", llvm::cast<tsuki::TypedefType>(qual_type)
                               ->getDecl()
                               ->getName()
                               .str()
                               .c_str());
      break;

    case tsuki::Type::Auto:
      printf("auto ");
      return DumpTypeName(CompilerType(type.GetTypeSystem(),
                                       llvm::cast<tsuki::AutoType>(qual_type)
                                           ->getDeducedType()
                                           .getAsOpaquePtr()));

    case tsuki::Type::Paren:
      printf("paren ");
      return DumpTypeName(CompilerType(
          type.GetTypeSystem(),
          llvm::cast<tsuki::ParenType>(qual_type)->desugar().getAsOpaquePtr()));

    default:
      printf("TypeSystemTsuki::DumpTypeName() type_class = %u", type_class);
      break;
    }
  }
}

tsuki::ClassTemplateDecl *TypeSystemTsuki::ParseClassTemplateDecl(
    tsuki::DeclContext *decl_ctx, OptionalTsukiModuleID owning_module,
    const char *parent_name, int tag_decl_kind,
    const TypeSystemTsuki::TemplateParameterInfos &template_param_infos) {
  if (template_param_infos.IsValid()) {
    std::string template_basename(parent_name);
    // With -gsimple-template-names we may omit template parameters in the name.
    if (auto i = template_basename.find('<'); i != std::string::npos)
      template_basename.erase(i);

    return CreateClassTemplateDecl(decl_ctx, owning_module,
                                   template_basename.c_str(), tag_decl_kind,
                                   template_param_infos);
  }
  return nullptr;
}

void TypeSystemTsuki::CompleteTagDecl(tsuki::TagDecl *decl) {
  SymbolFile *sym_file = GetSymbolFile();
  if (sym_file) {
    CompilerType tsuki_type = GetTypeForDecl(decl);
    if (tsuki_type)
      sym_file->CompleteType(tsuki_type);
  }
}

void TypeSystemTsuki::CompleteObjCInterfaceDecl(
    tsuki::ObjCInterfaceDecl *decl) {
  SymbolFile *sym_file = GetSymbolFile();
  if (sym_file) {
    CompilerType tsuki_type = GetTypeForDecl(decl);
    if (tsuki_type)
      sym_file->CompleteType(tsuki_type);
  }
}

DWARFASTParser *TypeSystemTsuki::GetDWARFParser() {
  if (!m_dwarf_ast_parser_up)
    m_dwarf_ast_parser_up = std::make_unique<DWARFASTParserTsuki>(*this);
  return m_dwarf_ast_parser_up.get();
}

PDBASTParser *TypeSystemTsuki::GetPDBParser() {
  if (!m_pdb_ast_parser_up)
    m_pdb_ast_parser_up = std::make_unique<PDBASTParser>(*this);
  return m_pdb_ast_parser_up.get();
}

npdb::PdbAstBuilder *TypeSystemTsuki::GetNativePDBParser() {
  if (!m_native_pdb_ast_parser_up)
    m_native_pdb_ast_parser_up =
        std::make_unique<npdb::PdbAstBuilderTsuki>(*this);
  return m_native_pdb_ast_parser_up.get();
}

bool TypeSystemTsuki::LayoutRecordType(
    const tsuki::RecordDecl *record_decl, uint64_t &bit_size,
    uint64_t &alignment,
    llvm::DenseMap<const tsuki::FieldDecl *, uint64_t> &field_offsets,
    llvm::DenseMap<const tsuki::CXXRecordDecl *, tsuki::CharUnits>
        &base_offsets,
    llvm::DenseMap<const tsuki::CXXRecordDecl *, tsuki::CharUnits>
        &vbase_offsets) {
  lldb_private::TsukiASTImporter *importer = nullptr;
  if (m_dwarf_ast_parser_up)
    importer = &m_dwarf_ast_parser_up->GetTsukiASTImporter();
  if (!importer && m_pdb_ast_parser_up)
    importer = &m_pdb_ast_parser_up->GetTsukiASTImporter();
  if (!importer && m_native_pdb_ast_parser_up)
    importer = &m_native_pdb_ast_parser_up->GetTsukiASTImporter();
  if (!importer)
    return false;

  return importer->LayoutRecordType(record_decl, bit_size, alignment,
                                    field_offsets, base_offsets, vbase_offsets);
}

// CompilerDecl override functions

ConstString TypeSystemTsuki::DeclGetName(void *opaque_decl) {
  if (opaque_decl) {
    tsuki::NamedDecl *nd =
        llvm::dyn_cast<NamedDecl>((tsuki::Decl *)opaque_decl);
    if (nd != nullptr)
      return ConstString(GetTypeNameForDecl(nd, /*qualified=*/false));
  }
  return ConstString();
}

static ConstString
ExtractMangledNameFromFunctionCallLabel(llvm::StringRef label) {
  auto label_or_err = FunctionCallLabel::fromString(label);
  if (!label_or_err) {
    llvm::consumeError(label_or_err.takeError());
    return {};
  }

  llvm::StringRef mangled = label_or_err->lookup_name;
  if (Mangled::IsMangledName(mangled))
    return ConstString(mangled);

  return {};
}

ConstString TypeSystemTsuki::DeclGetMangledName(void *opaque_decl) {
  tsuki::NamedDecl *nd = llvm::dyn_cast_or_null<tsuki::NamedDecl>(
      static_cast<tsuki::Decl *>(opaque_decl));

  if (!nd || llvm::isa<tsuki::ObjCMethodDecl>(nd))
    return {};

  tsuki::MangleContext *mc = getMangleContext();
  if (!mc || !mc->shouldMangleCXXName(nd))
    return {};

  // We have an LLDB FunctionCallLabel instead of an ordinary mangled name.
  // Extract the mangled name out of this label.
  if (const auto *label = nd->getAttr<AsmLabelAttr>())
    if (ConstString mangled =
            ExtractMangledNameFromFunctionCallLabel(label->getLabel()))
      return mangled;

  llvm::SmallVector<char, 1024> buf;
  llvm::raw_svector_ostream llvm_ostrm(buf);
  if (llvm::isa<tsuki::CXXConstructorDecl>(nd)) {
    mc->mangleName(
        tsuki::GlobalDecl(llvm::dyn_cast<tsuki::CXXConstructorDecl>(nd),
                          Ctor_Complete),
        llvm_ostrm);
  } else if (llvm::isa<tsuki::CXXDestructorDecl>(nd)) {
    mc->mangleName(
        tsuki::GlobalDecl(llvm::dyn_cast<tsuki::CXXDestructorDecl>(nd),
                          Dtor_Complete),
        llvm_ostrm);
  } else {
    mc->mangleName(nd, llvm_ostrm);
  }

  if (buf.size() > 0)
    return ConstString(buf.data(), buf.size());

  return {};
}

CompilerDeclContext TypeSystemTsuki::DeclGetDeclContext(void *opaque_decl) {
  if (opaque_decl)
    return CreateDeclContext(((tsuki::Decl *)opaque_decl)->getDeclContext());
  return CompilerDeclContext();
}

CompilerType TypeSystemTsuki::DeclGetFunctionReturnType(void *opaque_decl) {
  if (tsuki::FunctionDecl *func_decl =
          llvm::dyn_cast<tsuki::FunctionDecl>((tsuki::Decl *)opaque_decl))
    return GetType(func_decl->getReturnType());
  if (tsuki::ObjCMethodDecl *objc_method =
          llvm::dyn_cast<tsuki::ObjCMethodDecl>((tsuki::Decl *)opaque_decl))
    return GetType(objc_method->getReturnType());
  else
    return CompilerType();
}

size_t TypeSystemTsuki::DeclGetFunctionNumArguments(void *opaque_decl) {
  if (tsuki::FunctionDecl *func_decl =
          llvm::dyn_cast<tsuki::FunctionDecl>((tsuki::Decl *)opaque_decl))
    return func_decl->param_size();
  if (tsuki::ObjCMethodDecl *objc_method =
          llvm::dyn_cast<tsuki::ObjCMethodDecl>((tsuki::Decl *)opaque_decl))
    return objc_method->param_size();
  else
    return 0;
}

static CompilerContextKind GetCompilerKind(tsuki::Decl::Kind tsuki_kind,
                                           tsuki::DeclContext const *decl_ctx) {
  switch (tsuki_kind) {
  case Decl::TranslationUnit:
    return CompilerContextKind::TranslationUnit;
  case Decl::Namespace:
    return CompilerContextKind::Namespace;
  case Decl::Var:
    return CompilerContextKind::Variable;
  case Decl::Enum:
    return CompilerContextKind::Enum;
  case Decl::Typedef:
    return CompilerContextKind::Typedef;
  default:
    // Many other kinds have multiple values
    if (decl_ctx) {
      if (decl_ctx->isFunctionOrMethod())
        return CompilerContextKind::Function;
      if (decl_ctx->isRecord())
        return CompilerContextKind::ClassOrStruct | CompilerContextKind::Union;
    }
    break;
  }
  return CompilerContextKind::Any;
}

static void
InsertCompilerContext(TypeSystemTsuki *ts, tsuki::DeclContext *decl_ctx,
                      std::vector<lldb_private::CompilerContext> &context) {
  if (decl_ctx == nullptr)
    return;
  InsertCompilerContext(ts, decl_ctx->getParent(), context);
  tsuki::Decl::Kind tsuki_kind = decl_ctx->getDeclKind();
  if (tsuki_kind == Decl::TranslationUnit)
    return; // Stop at the translation unit.
  const CompilerContextKind compiler_kind =
      GetCompilerKind(tsuki_kind, decl_ctx);
  ConstString decl_ctx_name = ts->DeclContextGetName(decl_ctx);
  context.push_back({compiler_kind, decl_ctx_name});
}

std::vector<lldb_private::CompilerContext>
TypeSystemTsuki::DeclGetCompilerContext(void *opaque_decl) {
  std::vector<lldb_private::CompilerContext> context;
  ConstString decl_name = DeclGetName(opaque_decl);
  if (decl_name) {
    tsuki::Decl *decl = (tsuki::Decl *)opaque_decl;
    // Add the entire decl context first
    tsuki::DeclContext *decl_ctx = decl->getDeclContext();
    InsertCompilerContext(this, decl_ctx, context);
    // Now add the decl information
    auto compiler_kind =
        GetCompilerKind(decl->getKind(), dyn_cast<DeclContext>(decl));
    context.push_back({compiler_kind, decl_name});
  }
  return context;
}

CompilerType TypeSystemTsuki::DeclGetFunctionArgumentType(void *opaque_decl,
                                                          size_t idx) {
  if (tsuki::FunctionDecl *func_decl =
          llvm::dyn_cast<tsuki::FunctionDecl>((tsuki::Decl *)opaque_decl)) {
    if (idx < func_decl->param_size()) {
      ParmVarDecl *var_decl = func_decl->getParamDecl(idx);
      if (var_decl)
        return GetType(var_decl->getOriginalType());
    }
  } else if (tsuki::ObjCMethodDecl *objc_method =
                 llvm::dyn_cast<tsuki::ObjCMethodDecl>(
                     (tsuki::Decl *)opaque_decl)) {
    if (idx < objc_method->param_size())
      return GetType(objc_method->parameters()[idx]->getOriginalType());
  }
  return CompilerType();
}

Scalar TypeSystemTsuki::DeclGetConstantValue(void *opaque_decl) {
  tsuki::Decl *decl = static_cast<tsuki::Decl *>(opaque_decl);
  tsuki::VarDecl *var_decl = llvm::dyn_cast<tsuki::VarDecl>(decl);
  if (!var_decl)
    return Scalar();
  tsuki::Expr *init_expr = var_decl->getInit();
  if (!init_expr)
    return Scalar();
  std::optional<llvm::APSInt> value =
      init_expr->getIntegerConstantExpr(getASTContext());
  if (!value)
    return Scalar();
  return Scalar(*value);
}

// CompilerDeclContext functions

std::vector<CompilerDecl> TypeSystemTsuki::DeclContextFindDeclByName(
    void *opaque_decl_ctx, ConstString name, const bool ignore_using_decls) {
  std::vector<CompilerDecl> found_decls;
  SymbolFile *symbol_file = GetSymbolFile();
  if (opaque_decl_ctx && symbol_file) {
    DeclContext *root_decl_ctx = (DeclContext *)opaque_decl_ctx;
    std::set<DeclContext *> searched;
    std::multimap<DeclContext *, DeclContext *> search_queue;

    for (tsuki::DeclContext *decl_context = root_decl_ctx;
         decl_context != nullptr && found_decls.empty();
         decl_context = decl_context->getParent()) {
      search_queue.insert(std::make_pair(decl_context, decl_context));

      for (auto it = search_queue.find(decl_context); it != search_queue.end();
           it++) {
        if (!searched.insert(it->second).second)
          continue;
        symbol_file->ParseDeclsForContext(
            CreateDeclContext(it->second));

        for (tsuki::Decl *child : it->second->decls()) {
          if (tsuki::UsingDirectiveDecl *ud =
                  llvm::dyn_cast<tsuki::UsingDirectiveDecl>(child)) {
            if (ignore_using_decls)
              continue;
            tsuki::DeclContext *from = ud->getCommonAncestor();
            if (searched.find(ud->getNominatedNamespace()) == searched.end())
              search_queue.insert(
                  std::make_pair(from, ud->getNominatedNamespace()));
          } else if (tsuki::UsingDecl *ud =
                         llvm::dyn_cast<tsuki::UsingDecl>(child)) {
            if (ignore_using_decls)
              continue;
            for (tsuki::UsingShadowDecl *usd : ud->shadows()) {
              tsuki::Decl *target = usd->getTargetDecl();
              if (tsuki::NamedDecl *nd =
                      llvm::dyn_cast<tsuki::NamedDecl>(target)) {
                IdentifierInfo *ii = nd->getIdentifier();
                if (ii != nullptr && ii->getName() == name.AsCString(nullptr))
                  found_decls.push_back(GetCompilerDecl(nd));
              }
            }
          } else if (tsuki::NamedDecl *nd =
                         llvm::dyn_cast<tsuki::NamedDecl>(child)) {
            IdentifierInfo *ii = nd->getIdentifier();
            if (ii != nullptr && ii->getName() == name.AsCString(nullptr))
              found_decls.push_back(GetCompilerDecl(nd));
          }
        }
      }
    }
  }
  return found_decls;
}

// Look for child_decl_ctx's lookup scope in frame_decl_ctx and its parents,
// and return the number of levels it took to find it, or
// LLDB_INVALID_DECL_LEVEL if not found.  If the decl was imported via a using
// declaration, its name and/or type, if set, will be used to check that the
// decl found in the scope is a match.
//
// The optional name is required by languages (like C++) to handle using
// declarations like:
//
//     void poo();
//     namespace ns {
//         void foo();
//         void goo();
//     }
//     void bar() {
//         using ns::foo;
//         // CountDeclLevels returns 0 for 'foo', 1 for 'poo', and
//         // LLDB_INVALID_DECL_LEVEL for 'goo'.
//     }
//
// The optional type is useful in the case that there's a specific overload
// that we're looking for that might otherwise be shadowed, like:
//
//     void foo(int);
//     namespace ns {
//         void foo();
//     }
//     void bar() {
//         using ns::foo;
//         // CountDeclLevels returns 0 for { 'foo', void() },
//         // 1 for { 'foo', void(int) }, and
//         // LLDB_INVALID_DECL_LEVEL for { 'foo', void(int, int) }.
//     }
//
// NOTE: Because file statics are at the TranslationUnit along with globals, a
// function at file scope will return the same level as a function at global
// scope. Ideally we'd like to treat the file scope as an additional scope just
// below the global scope.  More work needs to be done to recognise that, if
// the decl we're trying to look up is static, we should compare its source
// file with that of the current scope and return a lower number for it.
uint32_t TypeSystemTsuki::CountDeclLevels(tsuki::DeclContext *frame_decl_ctx,
                                          tsuki::DeclContext *child_decl_ctx,
                                          ConstString *child_name,
                                          CompilerType *child_type) {
  SymbolFile *symbol_file = GetSymbolFile();
  if (frame_decl_ctx && symbol_file) {
    std::set<DeclContext *> searched;
    std::multimap<DeclContext *, DeclContext *> search_queue;

    // Get the lookup scope for the decl we're trying to find.
    tsuki::DeclContext *parent_decl_ctx = child_decl_ctx->getParent();

    // Look for it in our scope's decl context and its parents.
    uint32_t level = 0;
    for (tsuki::DeclContext *decl_ctx = frame_decl_ctx; decl_ctx != nullptr;
         decl_ctx = decl_ctx->getParent()) {
      if (!decl_ctx->isLookupContext())
        continue;
      if (decl_ctx == parent_decl_ctx)
        // Found it!
        return level;
      search_queue.insert(std::make_pair(decl_ctx, decl_ctx));
      for (auto it = search_queue.find(decl_ctx); it != search_queue.end();
           it++) {
        if (searched.find(it->second) != searched.end())
          continue;

        // Currently DWARF has one shared translation unit for all Decls at top
        // level, so this would erroneously find using statements anywhere.  So
        // don't look at the top-level translation unit.
        // TODO fix this and add a testcase that depends on it.

        if (llvm::isa<tsuki::TranslationUnitDecl>(it->second))
          continue;

        searched.insert(it->second);
        symbol_file->ParseDeclsForContext(
            CreateDeclContext(it->second));

        for (tsuki::Decl *child : it->second->decls()) {
          if (tsuki::UsingDirectiveDecl *ud =
                  llvm::dyn_cast<tsuki::UsingDirectiveDecl>(child)) {
            tsuki::DeclContext *ns = ud->getNominatedNamespace();
            if (ns == parent_decl_ctx)
              // Found it!
              return level;
            tsuki::DeclContext *from = ud->getCommonAncestor();
            if (searched.find(ns) == searched.end())
              search_queue.insert(std::make_pair(from, ns));
          } else if (child_name) {
            if (tsuki::UsingDecl *ud =
                    llvm::dyn_cast<tsuki::UsingDecl>(child)) {
              for (tsuki::UsingShadowDecl *usd : ud->shadows()) {
                tsuki::Decl *target = usd->getTargetDecl();
                tsuki::NamedDecl *nd = llvm::dyn_cast<tsuki::NamedDecl>(target);
                if (!nd)
                  continue;
                // Check names.
                IdentifierInfo *ii = nd->getIdentifier();
                if (ii == nullptr ||
                    ii->getName() != child_name->AsCString(nullptr))
                  continue;
                // Check types, if one was provided.
                if (child_type) {
                  CompilerType tsuki_type = GetTypeForDecl(nd);
                  if (!AreTypesSame(tsuki_type, *child_type,
                                    /*ignore_qualifiers=*/true))
                    continue;
                }
                // Found it!
                return level;
              }
            }
          }
        }
      }
      ++level;
    }
  }
  return LLDB_INVALID_DECL_LEVEL;
}

ConstString TypeSystemTsuki::DeclContextGetName(void *opaque_decl_ctx) {
  if (opaque_decl_ctx) {
    tsuki::NamedDecl *named_decl =
        llvm::dyn_cast<tsuki::NamedDecl>((tsuki::DeclContext *)opaque_decl_ctx);
    if (named_decl) {
      std::string name;
      llvm::raw_string_ostream stream{name};
      auto policy = GetTypePrintingPolicy();
      policy.AlwaysIncludeTypeForTemplateArgument = true;
      named_decl->getNameForDiagnostic(stream, policy, /*qualified=*/false);
      return ConstString(name);
    }
  }
  return ConstString();
}

ConstString
TypeSystemTsuki::DeclContextGetScopeQualifiedName(void *opaque_decl_ctx) {
  if (opaque_decl_ctx) {
    tsuki::NamedDecl *named_decl =
        llvm::dyn_cast<tsuki::NamedDecl>((tsuki::DeclContext *)opaque_decl_ctx);
    if (named_decl)
      return ConstString(GetTypeNameForDecl(named_decl));
  }
  return ConstString();
}

bool TypeSystemTsuki::DeclContextIsClassMethod(void *opaque_decl_ctx) {
  if (!opaque_decl_ctx)
    return false;

  tsuki::DeclContext *decl_ctx = (tsuki::DeclContext *)opaque_decl_ctx;
  if (llvm::isa<tsuki::ObjCMethodDecl>(decl_ctx)) {
    return true;
  } else if (llvm::isa<tsuki::CXXMethodDecl>(decl_ctx)) {
    return true;
  } else if (tsuki::FunctionDecl *fun_decl =
                 llvm::dyn_cast<tsuki::FunctionDecl>(decl_ctx)) {
    if (std::optional<TsukiASTMetadata> metadata = GetMetadata(fun_decl))
      return metadata->HasObjectPtr();
  }

  return false;
}

std::vector<lldb_private::CompilerContext>
TypeSystemTsuki::DeclContextGetCompilerContext(void *opaque_decl_ctx) {
  auto *decl_ctx = (tsuki::DeclContext *)opaque_decl_ctx;
  std::vector<lldb_private::CompilerContext> context;
  InsertCompilerContext(this, decl_ctx, context);
  return context;
}

bool TypeSystemTsuki::DeclContextIsContainedInLookup(
    void *opaque_decl_ctx, void *other_opaque_decl_ctx) {
  auto *decl_ctx = (tsuki::DeclContext *)opaque_decl_ctx;
  auto *other = (tsuki::DeclContext *)other_opaque_decl_ctx;

  // If we have an inline or anonymous namespace, then the lookup of the
  // parent context also includes those namespace contents.
  auto is_transparent_lookup_allowed = [](tsuki::DeclContext *DC) {
    if (DC->isInlineNamespace())
      return true;

    if (auto const *NS = dyn_cast<NamespaceDecl>(DC))
      return NS->isAnonymousNamespace();

    return false;
  };

  do {
    // A decl context always includes its own contents in its lookup.
    if (decl_ctx == other)
      return true;
  } while (is_transparent_lookup_allowed(other) &&
           (other = other->getParent()));

  return false;
}

lldb::LanguageType
TypeSystemTsuki::DeclContextGetLanguage(void *opaque_decl_ctx) {
  if (!opaque_decl_ctx)
    return eLanguageTypeUnknown;

  auto *decl_ctx = (tsuki::DeclContext *)opaque_decl_ctx;
  if (llvm::isa<tsuki::ObjCMethodDecl>(decl_ctx)) {
    return eLanguageTypeObjC;
  } else if (llvm::isa<tsuki::CXXMethodDecl>(decl_ctx)) {
    return eLanguageTypeC_plus_plus;
  } else if (auto *fun_decl = llvm::dyn_cast<tsuki::FunctionDecl>(decl_ctx)) {
    if (std::optional<TsukiASTMetadata> metadata = GetMetadata(fun_decl))
      return metadata->GetObjectPtrLanguage();
  }

  return eLanguageTypeUnknown;
}

static bool IsTsukiDeclContext(const CompilerDeclContext &dc) {
  return dc.IsValid() && isa<TypeSystemTsuki>(dc.GetTypeSystem());
}

tsuki::DeclContext *
TypeSystemTsuki::DeclContextGetAsDeclContext(const CompilerDeclContext &dc) {
  if (IsTsukiDeclContext(dc))
    return (tsuki::DeclContext *)dc.GetOpaqueDeclContext();
  return nullptr;
}

ObjCMethodDecl *
TypeSystemTsuki::DeclContextGetAsObjCMethodDecl(const CompilerDeclContext &dc) {
  if (IsTsukiDeclContext(dc))
    return llvm::dyn_cast<tsuki::ObjCMethodDecl>(
        (tsuki::DeclContext *)dc.GetOpaqueDeclContext());
  return nullptr;
}

CXXMethodDecl *
TypeSystemTsuki::DeclContextGetAsCXXMethodDecl(const CompilerDeclContext &dc) {
  if (IsTsukiDeclContext(dc))
    return llvm::dyn_cast<tsuki::CXXMethodDecl>(
        (tsuki::DeclContext *)dc.GetOpaqueDeclContext());
  return nullptr;
}

tsuki::FunctionDecl *
TypeSystemTsuki::DeclContextGetAsFunctionDecl(const CompilerDeclContext &dc) {
  if (IsTsukiDeclContext(dc))
    return llvm::dyn_cast<tsuki::FunctionDecl>(
        (tsuki::DeclContext *)dc.GetOpaqueDeclContext());
  return nullptr;
}

tsuki::NamespaceDecl *
TypeSystemTsuki::DeclContextGetAsNamespaceDecl(const CompilerDeclContext &dc) {
  if (IsTsukiDeclContext(dc))
    return llvm::dyn_cast<tsuki::NamespaceDecl>(
        (tsuki::DeclContext *)dc.GetOpaqueDeclContext());
  return nullptr;
}

std::optional<TsukiASTMetadata>
TypeSystemTsuki::DeclContextGetMetaData(const CompilerDeclContext &dc,
                                        const Decl *object) {
  TypeSystemTsuki *ast = llvm::cast<TypeSystemTsuki>(dc.GetTypeSystem());
  return ast->GetMetadata(object);
}

tsuki::ASTContext *
TypeSystemTsuki::DeclContextGetTypeSystemTsuki(const CompilerDeclContext &dc) {
  TypeSystemTsuki *ast =
      llvm::dyn_cast_or_null<TypeSystemTsuki>(dc.GetTypeSystem());
  if (ast)
    return &ast->getASTContext();
  return nullptr;
}

void TypeSystemTsuki::RequireCompleteType(CompilerType type) {
  // Technically, enums can be incomplete too, but we don't handle those as they
  // are emitted even under -flimit-debug-info.
  if (!TypeSystemTsuki::IsCXXClassType(type) &&
      !TypeSystemTsuki::IsObjCObjectOrInterfaceType(type))
    return;

  if (type.GetCompleteType())
    return;

  // No complete definition in this module.  Mark the class as complete to
  // satisfy local ast invariants, but make a note of the fact that
  // it is not _really_ complete so we can later search for a definition in a
  // different module.
  // Since we provide layout assistance, layouts of types containing this class
  // will be correct even if we  are not able to find the definition elsewhere.
  bool started = TypeSystemTsuki::StartTagDeclarationDefinition(type);
  lldbassert(started && "Unable to start a class type definition.");
  TypeSystemTsuki::CompleteTagDeclarationDefinition(type);
  const tsuki::TagDecl *td = TsukiUtil::GetAsTagDecl(type);
  auto ts = type.GetTypeSystem<TypeSystemTsuki>();
  if (ts)
    ts->SetDeclIsForcefullyCompleted(td);
}

namespace {
/// A specialized scratch AST used within ScratchTypeSystemTsuki.
/// These are the ASTs backing the different IsolatedASTKinds. They behave
/// like a normal ScratchTypeSystemTsuki but they don't own their own
/// persistent  storage or target reference.
class SpecializedScratchAST : public TypeSystemTsuki {
public:
  /// \param name The display name of the TypeSystemTsuki instance.
  /// \param triple The triple used for the TypeSystemTsuki instance.
  /// \param ast_source The TsukiASTSource that should be used to complete
  ///                   type information.
  SpecializedScratchAST(llvm::StringRef name, llvm::Triple triple,
                        std::unique_ptr<TsukiASTSource> ast_source)
      : TypeSystemTsuki(name, triple),
        m_scratch_ast_source_up(std::move(ast_source)) {
    // Setup the TsukiASTSource to complete this AST.
    m_scratch_ast_source_up->InstallASTContext(*this);
    llvm::IntrusiveRefCntPtr<tsuki::ExternalASTSource> proxy_ast_source =
        m_scratch_ast_source_up->CreateProxy();
    SetExternalSource(proxy_ast_source);
  }

  /// The ExternalASTSource that performs lookups and completes types.
  std::unique_ptr<TsukiASTSource> m_scratch_ast_source_up;
};
} // namespace

char ScratchTypeSystemTsuki::ID;
const std::nullopt_t ScratchTypeSystemTsuki::DefaultAST = std::nullopt;

ScratchTypeSystemTsuki::ScratchTypeSystemTsuki(Target &target,
                                               llvm::Triple triple)
    : TypeSystemTsuki("scratch ASTContext", triple), m_triple(triple),
      m_target_wp(target.shared_from_this()),
      m_persistent_variables(
          new TsukiPersistentVariables(target.shared_from_this())) {
  m_scratch_ast_source_up = CreateASTSource();
  m_scratch_ast_source_up->InstallASTContext(*this);
  llvm::IntrusiveRefCntPtr<tsuki::ExternalASTSource> proxy_ast_source =
      m_scratch_ast_source_up->CreateProxy();
  SetExternalSource(proxy_ast_source);
}

void ScratchTypeSystemTsuki::Finalize() {
  TypeSystemTsuki::Finalize();
  m_scratch_ast_source_up.reset();
}

TypeSystemTsukiSP
ScratchTypeSystemTsuki::GetForTarget(Target &target,
                                     std::optional<IsolatedASTKind> ast_kind,
                                     bool create_on_demand) {
  auto type_system_or_err = target.GetScratchTypeSystemForLanguage(
      lldb::eLanguageTypeC, create_on_demand);
  if (auto err = type_system_or_err.takeError()) {
    LLDB_LOG_ERROR(GetLog(LLDBLog::Target), std::move(err),
                   "Couldn't get scratch TypeSystemTsuki: {0}");
    return nullptr;
  }
  auto ts_sp = *type_system_or_err;
  ScratchTypeSystemTsuki *scratch_ast =
      llvm::dyn_cast_or_null<ScratchTypeSystemTsuki>(ts_sp.get());
  if (!scratch_ast)
    return nullptr;
  // If no dedicated sub-AST was requested, just return the main AST.
  if (ast_kind == DefaultAST)
    return std::static_pointer_cast<TypeSystemTsuki>(ts_sp);
  // Search the sub-ASTs.
  return std::static_pointer_cast<TypeSystemTsuki>(
      scratch_ast->GetIsolatedAST(*ast_kind).shared_from_this());
}

/// Returns a human-readable name that uniquely identifiers the sub-AST kind.
static llvm::StringRef
GetNameForIsolatedASTKind(ScratchTypeSystemTsuki::IsolatedASTKind kind) {
  switch (kind) {
  case ScratchTypeSystemTsuki::IsolatedASTKind::CppModules:
    return "C++ modules";
  }
  llvm_unreachable("Unimplemented IsolatedASTKind?");
}

void ScratchTypeSystemTsuki::Dump(llvm::raw_ostream &output,
                                  llvm::StringRef filter, bool show_color) {
  // First dump the main scratch AST.
  output << "State of scratch Tsuki type system:\n";
  TypeSystemTsuki::Dump(output, filter, show_color);

  // Now sort the isolated sub-ASTs.
  typedef std::pair<IsolatedASTKey, TypeSystem *> KeyAndTS;
  std::vector<KeyAndTS> sorted_typesystems;
  for (const auto &a : m_isolated_asts)
    sorted_typesystems.emplace_back(a.first, a.second.get());
  llvm::stable_sort(sorted_typesystems, llvm::less_first());

  // Dump each sub-AST too.
  for (const auto &a : sorted_typesystems) {
    IsolatedASTKind kind =
        static_cast<ScratchTypeSystemTsuki::IsolatedASTKind>(a.first);
    output << "State of scratch Tsuki type subsystem "
           << GetNameForIsolatedASTKind(kind) << ":\n";
    a.second->Dump(output, filter, show_color);
  }
}

UserExpression *ScratchTypeSystemTsuki::GetUserExpression(
    llvm::StringRef expr, llvm::StringRef prefix, SourceLanguage language,
    Expression::ResultType desired_type,
    const EvaluateExpressionOptions &options, ValueObject *ctx_obj) {
  TargetSP target_sp = m_target_wp.lock();
  if (!target_sp)
    return nullptr;

  return new TsukiUserExpression(*target_sp.get(), expr, prefix, language,
                                 desired_type, options, ctx_obj);
}

FunctionCaller *ScratchTypeSystemTsuki::GetFunctionCaller(
    const CompilerType &return_type, const Address &function_address,
    const ValueList &arg_value_list, const char *name) {
  TargetSP target_sp = m_target_wp.lock();
  if (!target_sp)
    return nullptr;

  Process *process = target_sp->GetProcessSP().get();
  if (!process)
    return nullptr;

  return new TsukiFunctionCaller(*process, return_type, function_address,
                                 arg_value_list, name);
}

std::unique_ptr<UtilityFunction>
ScratchTypeSystemTsuki::CreateUtilityFunction(std::string text,
                                              std::string name) {
  TargetSP target_sp = m_target_wp.lock();
  if (!target_sp)
    return {};

  return std::make_unique<TsukiUtilityFunction>(
      *target_sp.get(), std::move(text), std::move(name),
      target_sp->GetDebugUtilityExpression());
}

PersistentExpressionState *
ScratchTypeSystemTsuki::GetPersistentExpressionState() {
  return m_persistent_variables.get();
}

void ScratchTypeSystemTsuki::ForgetSource(ASTContext *src_ctx,
                                          TsukiASTImporter &importer) {
  // Remove it as a source from the main AST.
  importer.ForgetSource(&getASTContext(), src_ctx);
  // Remove it as a source from all created sub-ASTs.
  for (const auto &a : m_isolated_asts)
    importer.ForgetSource(&a.second->getASTContext(), src_ctx);
}

std::unique_ptr<TsukiASTSource> ScratchTypeSystemTsuki::CreateASTSource() {
  return std::make_unique<TsukiASTSource>(
      m_target_wp.lock()->shared_from_this(),
      m_persistent_variables->GetTsukiASTImporter());
}

static llvm::StringRef
GetSpecializedASTName(ScratchTypeSystemTsuki::IsolatedASTKind feature) {
  switch (feature) {
  case ScratchTypeSystemTsuki::IsolatedASTKind::CppModules:
    return "scratch ASTContext for C++ module types";
  }
  llvm_unreachable("Unimplemented ASTFeature kind?");
}

TypeSystemTsuki &ScratchTypeSystemTsuki::GetIsolatedAST(
    ScratchTypeSystemTsuki::IsolatedASTKind feature) {
  auto found_ast = m_isolated_asts.find(feature);
  if (found_ast != m_isolated_asts.end())
    return *found_ast->second;

  // Couldn't find the requested sub-AST, so create it now.
  std::shared_ptr<TypeSystemTsuki> new_ast_sp =
      std::make_shared<SpecializedScratchAST>(GetSpecializedASTName(feature),
                                              m_triple, CreateASTSource());
  m_isolated_asts.insert({feature, new_ast_sp});
  return *new_ast_sp;
}

bool TypeSystemTsuki::IsForcefullyCompleted(lldb::opaque_compiler_type_t type) {
  if (type) {
    tsuki::QualType qual_type(GetQualType(type));
    const tsuki::RecordType *record_type =
        llvm::dyn_cast<tsuki::RecordType>(qual_type.getTypePtr());
    if (record_type) {
      const tsuki::RecordDecl *record_decl =
          record_type->getDecl()->getDefinitionOrSelf();
      if (std::optional<TsukiASTMetadata> metadata = GetMetadata(record_decl))
        return metadata->IsForcefullyCompleted();
    }
  }
  return false;
}

bool TypeSystemTsuki::SetDeclIsForcefullyCompleted(const tsuki::TagDecl *td) {
  if (td == nullptr)
    return false;
  std::optional<TsukiASTMetadata> metadata = GetMetadata(td);
  if (!metadata)
    return false;
  m_has_forcefully_completed_types = true;
  metadata->SetIsForcefullyCompleted();
  SetMetadata(td, *metadata);

  return true;
}

void TypeSystemTsuki::LogCreation() const {
  if (auto *log = GetLog(LLDBLog::Expressions))
    LLDB_LOG(log, "Created new TypeSystem for (ASTContext*){0:x} '{1}'",
             &getASTContext(), getDisplayName());
}
