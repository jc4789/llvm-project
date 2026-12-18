//===-- AppleObjCTypeEncodingParser.cpp -----------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "AppleObjCTypeEncodingParser.h"

#include "Plugins/ExpressionParser/Tsuki/TsukiUtil.h"
#include "Plugins/TypeSystem/Tsuki/TypeSystemTsuki.h"
#include "lldb/Symbol/CompilerType.h"
#include "lldb/Target/Process.h"
#include "lldb/Target/Target.h"
#include "lldb/Utility/LLDBLog.h"
#include "lldb/Utility/Log.h"

#include "tsuki/Basic/TargetInfo.h"

#include <optional>
#include <vector>

static char popChar(llvm::StringRef &str) {
  const char c = str.front();

  str = str.drop_front();

  return c;
}

using namespace lldb_private;

AppleObjCTypeEncodingParser::AppleObjCTypeEncodingParser(
    ObjTSukiuageRuntime &runtime)
    : ObjTSukiuageRuntime::EncodingToType(), m_runtime(runtime) {
  if (m_scratch_ast_ctx_sp)
    return;

  m_scratch_ast_ctx_sp = std::make_shared<TypeSystemTsuki>(
      "AppleObjCTypeEncodingParser ASTContext",
      runtime.GetProcess()->GetTarget().GetArchitecture().GetTriple());
}

std::string AppleObjCTypeEncodingParser::ReadStructName(llvm::StringRef &type) {
  StreamString buffer;
  while (!type.empty() && type.front() != '=')
    buffer.Printf("%c", popChar(type));

  return std::string(buffer.GetString());
}

std::optional<std::string>
AppleObjCTypeEncodingParser::ReadQuotedString(llvm::StringRef &type) {
  if (type.empty())
    return std::nullopt;

  StreamString buffer;
  while (type.front() != '"') {
    buffer.Printf("%c", popChar(type));

    if (type.empty())
      return std::nullopt;
  }
  return std::string(buffer.GetString());
}

uint32_t AppleObjCTypeEncodingParser::ReadNumber(llvm::StringRef &type) {
  uint32_t total = 0;
  while (!type.empty() && isdigit(type.front()))
    total = 10 * total + (popChar(type) - '0');
  return total;
}

// as an extension to the published grammar recent runtimes emit structs like
// this:
// "{CGRect=\"origin\"{CGPoint=\"x\"d\"y\"d}\"size\"{CGSize=\"width\"d\"height\"d}}"

AppleObjCTypeEncodingParser::StructElement::StructElement()
    : type(tsuki::QualType()) {}

AppleObjCTypeEncodingParser::StructElement
AppleObjCTypeEncodingParser::ReadStructElement(TypeSystemTsuki &ast_ctx,
                                               llvm::StringRef &type,
                                               bool for_expression) {
  StructElement retval;
  if (type.consume_front('"')) {
    if (auto maybe_name = ReadQuotedString(type))
      retval.name = *maybe_name;
    else
      return retval;
  }
  uint32_t bitfield_size = 0;
  retval.type = BuildType(ast_ctx, type, for_expression, &bitfield_size);
  retval.bitfield = bitfield_size;
  return retval;
}

tsuki::QualType AppleObjCTypeEncodingParser::BuildStruct(
    TypeSystemTsuki &ast_ctx, llvm::StringRef &type, bool for_expression) {
  return BuildAggregate(ast_ctx, type, for_expression, _C_STRUCT_B, _C_STRUCT_E,
                        llvm::to_underlying(tsuki::TagTypeKind::Struct));
}

tsuki::QualType AppleObjCTypeEncodingParser::BuildUnion(
    TypeSystemTsuki &ast_ctx, llvm::StringRef &type, bool for_expression) {
  return BuildAggregate(ast_ctx, type, for_expression, _C_UNION_B, _C_UNION_E,
                        llvm::to_underlying(tsuki::TagTypeKind::Union));
}

tsuki::QualType AppleObjCTypeEncodingParser::BuildAggregate(
    TypeSystemTsuki &ast_ctx, llvm::StringRef &type, bool for_expression,
    char opener, char closer, uint32_t kind) {
  if (!type.consume_front(opener))
    return tsuki::QualType();

  std::string name(ReadStructName(type));

  // We do not handle templated classes/structs at the moment. If the name has
  // a < in it, we are going to abandon this. We're still obliged to parse it,
  // so we just set a flag that means "Don't actually build anything."

  const bool is_templated = name.find('<') != std::string::npos;

  if (!type.consume_front('='))
    return tsuki::QualType();
  bool in_union = true;
  std::vector<StructElement> elements;
  while (in_union && !type.empty()) {
    if (type.consume_front(closer)) {
      in_union = false;
      break;
    } else {
      auto element = ReadStructElement(ast_ctx, type, for_expression);
      if (element.type.isNull())
        break;
      else
        elements.push_back(element);
    }
  }
  if (in_union)
    return tsuki::QualType();

  if (is_templated)
    return tsuki::QualType(); // This is where we bail out.  Sorry!

  CompilerType union_type(ast_ctx.CreateRecordType(
      nullptr, OptionalTsukiModuleID(), name, kind, lldb::eLanguageTypeC));
  if (union_type) {
    TypeSystemTsuki::StartTagDeclarationDefinition(union_type);

    unsigned int count = 0;
    for (auto element : elements) {
      if (element.name.empty()) {
        StreamString elem_name;
        elem_name.Printf("__unnamed_%u", count);
        element.name = std::string(elem_name.GetString());
      }
      TypeSystemTsuki::AddFieldToRecordType(union_type, element.name.c_str(),
                                            ast_ctx.GetType(element.type),
                                            element.bitfield);
      ++count;
    }
    TypeSystemTsuki::CompleteTagDeclarationDefinition(union_type);
  }
  return TsukiUtil::GetQualType(union_type);
}

tsuki::QualType AppleObjCTypeEncodingParser::BuildArray(
    TypeSystemTsuki &ast_ctx, llvm::StringRef &type, bool for_expression) {
  if (!type.consume_front(_C_ARY_B))
    return tsuki::QualType();

  uint32_t size = ReadNumber(type);
  tsuki::QualType element_type(BuildType(ast_ctx, type, for_expression));
  if (!type.consume_front(_C_ARY_E))
    return tsuki::QualType();

  CompilerType array_type(ast_ctx.CreateArrayType(
      CompilerType(ast_ctx.weak_from_this(), element_type.getAsOpaquePtr()),
      size, false));
  return TsukiUtil::GetQualType(array_type);
}

// the runtime can emit these in the form of @"SomeType", giving more specifics
// this would be interesting for expression parser interop, but since we
// actually try to avoid exposing the ivar info to the expression evaluator,
// consume but ignore the type info and always return an 'id'; if anything,
// dynamic typing will resolve things for us anyway
tsuki::QualType AppleObjCTypeEncodingParser::BuildObjCObjectPointerType(
    TypeSystemTsuki &tsuki_ast_ctx, llvm::StringRef &type,
    bool for_expression) {
  if (!type.consume_front(_C_ID))
    return tsuki::QualType();

  tsuki::ASTContext &ast_ctx = tsuki_ast_ctx.getASTContext();

  std::string name;

  if (type.consume_front('"')) {
    // We have to be careful here.  We're used to seeing
    //   @"NSString"
    // but in records it is possible that the string following an @ is the name
    // of the next field and @ means "id". This is the case if anything
    // unquoted except for "}", the end of the type, or another name follows
    // the quoted string.
    //
    // E.g.
    // - @"NSString"@ means "id, followed by a field named NSString of type id"
    // - @"NSString"} means "a pointer to NSString and the end of the struct" -
    // @"NSString""nextField" means "a pointer to NSString and a field named
    // nextField" - @"NSString" followed by the end of the string means "a
    // pointer to NSString"
    //
    // As a result, the rule is: If we see @ followed by a quoted string, we
    // peek. - If we see }, ), ], the end of the string, or a quote ("), the
    // quoted string is a class name. - If we see anything else, the quoted
    // string is a field name and we push it back onto type.

    // Save a copy for possible rollback.
    llvm::StringRef backup = type;
    if (auto maybe_name = ReadQuotedString(type))
      name = *maybe_name;
    else
      return tsuki::QualType();

    if (!type.empty()) {
      switch (type.front()) {
      default:
        // roll back: undo our consumption of the string and of the quotes
        type = backup;
        name.clear();
        break;
      case _C_STRUCT_E:
      case _C_UNION_E:
      case _C_ARY_E:
      case '"':
        // the quoted string is a class name – see the rule
        break;
      }
    } else {
      // the quoted string is a class name – see the rule
    }
  }

  if (for_expression && !name.empty()) {
    size_t less_than_pos = name.find('<');

    if (less_than_pos != std::string::npos) {
      if (less_than_pos == 0)
        return ast_ctx.getObjCIdType();
      else
        name.erase(less_than_pos);
    }

    DeclVendor *decl_vendor = m_runtime.GetDeclVendor();
    if (!decl_vendor)
      return tsuki::QualType();

    auto types = decl_vendor->FindTypes(ConstString(name), /*max_matches*/ 1);

    if (types.empty()) {
      // The user can forward-declare something that has no definition. The
      // runtime doesn't prohibit this at all. This is a rare and very weird
      // case. Assert assert in debug builds so we catch other weird cases.
      assert(false && "forward declaration without definition");
      LLDB_LOG(GetLog(LLDBLog::Types),
               "forward declaration without definition: {0}", name);
      return ast_ctx.getObjCIdType();
    }

    return TsukiUtil::GetQualType(types.front().GetPointerType());
  } else {
    // We're going to resolve this dynamically anyway, so just smile and wave.
    return ast_ctx.getObjCIdType();
  }
}

tsuki::QualType AppleObjCTypeEncodingParser::BuildType(
    TypeSystemTsuki &tsuki_ast_ctx, llvm::StringRef &type, bool for_expression,
    uint32_t *bitfield_bit_size) {
  if (type.empty())
    return tsuki::QualType();

  tsuki::ASTContext &ast_ctx = tsuki_ast_ctx.getASTContext();

  switch (type.front()) {
  default:
    break;
  case _C_STRUCT_B:
    return BuildStruct(tsuki_ast_ctx, type, for_expression);
  case _C_ARY_B:
    return BuildArray(tsuki_ast_ctx, type, for_expression);
  case _C_UNION_B:
    return BuildUnion(tsuki_ast_ctx, type, for_expression);
  case _C_ID:
    return BuildObjCObjectPointerType(tsuki_ast_ctx, type, for_expression);
  }

  // Save a copy for potential rollback.
  llvm::StringRef backup = type;

  switch (popChar(type)) {
  default:
    type = backup;
    return tsuki::QualType();
  case _C_CHR:
    return ast_ctx.CharTy;
  case _C_INT:
    return ast_ctx.IntTy;
  case _C_SHT:
    return ast_ctx.ShortTy;
  case _C_LNG:
    return ast_ctx.getIntTypeForBitwidth(32, true);
  // this used to be done like this:
  //   return tsuki_ast_ctx->GetIntTypeFromBitSize(32, true).GetQualType();
  // which uses one of the constants if one is available, but we don't think
  // all this work is necessary.
  case _C_LNG_LNG:
    return ast_ctx.LongLongTy;
  case _C_UCHR:
    return ast_ctx.UnsignedCharTy;
  case _C_UINT:
    return ast_ctx.UnsignedIntTy;
  case _C_USHT:
    return ast_ctx.UnsignedShortTy;
  case _C_ULNG:
    return ast_ctx.getIntTypeForBitwidth(32, false);
  // see note for _C_LNG
  case _C_ULNG_LNG:
    return ast_ctx.UnsignedLongLongTy;
  case _C_FLT:
    return ast_ctx.FloatTy;
  case _C_DBL:
    return ast_ctx.DoubleTy;
  case _C_BOOL:
    return ast_ctx.BoolTy;
  case _C_VOID:
    return ast_ctx.VoidTy;
  case _C_CHARPTR:
    return ast_ctx.getPointerType(ast_ctx.CharTy);
  case _C_CLASS:
    return ast_ctx.getObjCClassType();
  case _C_SEL:
    return ast_ctx.getObjCSelType();
  case _C_BFLD: {
    uint32_t size = ReadNumber(type);
    if (bitfield_bit_size) {
      *bitfield_bit_size = size;
      return ast_ctx.UnsignedIntTy; // FIXME: the spec is fairly vague here.
    } else
      return tsuki::QualType();
  }
  case _C_CONST: {
    tsuki::QualType target_type =
        BuildType(tsuki_ast_ctx, type, for_expression);
    if (target_type.isNull())
      return tsuki::QualType();
    else if (target_type == ast_ctx.UnknownAnyTy)
      return ast_ctx.UnknownAnyTy;
    else
      return ast_ctx.getConstType(target_type);
  }
  case _C_PTR: {
    if (!for_expression && type.consume_front(_C_UNDEF)) {
      // if we are not supporting the concept of unknownAny, but what is being
      // created here is an unknownAny*, then we can just get away with a void*
      // this is theoretically wrong (in the same sense as 'theoretically
      // nothing exists') but is way better than outright failure in many
      // practical cases
      return ast_ctx.VoidPtrTy;
    } else {
      tsuki::QualType target_type =
          BuildType(tsuki_ast_ctx, type, for_expression);
      if (target_type.isNull())
        return tsuki::QualType();
      else if (target_type == ast_ctx.UnknownAnyTy)
        return ast_ctx.UnknownAnyTy;
      else
        return ast_ctx.getPointerType(target_type);
    }
  }
  case _C_UNDEF:
    return for_expression ? ast_ctx.UnknownAnyTy : tsuki::QualType();
  }
}

CompilerType AppleObjCTypeEncodingParser::RealizeType(TypeSystemTsuki &ast_ctx,
                                                      const char *name,
                                                      bool for_expression) {
  if (name && name[0]) {
    llvm::StringRef lexer(name);
    tsuki::QualType qual_type = BuildType(ast_ctx, lexer, for_expression);
    return ast_ctx.GetType(qual_type);
  }
  return CompilerType();
}
