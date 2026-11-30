//===--- NocturneDemangle.cpp - Nocturne native C++ ABI demangler ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Standalone LL(1) recursive-descent demangler for the Nocturne native 64-bit
/// C++ ABI (`N!` encoding with length-prefixed UTF-8 identifiers and 0-based
/// `#<k>` back-references, see docs/nocturne-cxx-abi.md §5.1–§5.3).
///
/// Parses the complete closed BNF in §5.1–§5.3 in exact 1:1 lockstep with
/// clang/lib/AST/NocturneMangle.cpp.
///
//===----------------------------------------------------------------------===//

#include "llvm/Demangle/Demangle.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

struct SplitType {
  std::string Left;
  std::string Right;
  bool SuffixQual = false;

  std::string flatten() const { return Left + Right; }
};

struct ThunkAdj {
  std::string NonVirtual;
  bool HasVirtual = false;
  std::string Virtual;
};

struct PathInfo {
  bool EndsWithCtor = false;
  bool EndsWithDtor = false;
};

class NocturneDemangler {
  static constexpr size_t MaxRecursionDepth = 256;
  static constexpr size_t MaxOutputSize = 1024 * 1024;
  static constexpr size_t MaxSubstitutions = 65536;

  std::string_view Input;
  size_t Pos = 0;
  size_t Depth = 0;

  /// Per-symbol 0-based back-reference table synchronized 1:1 with
  /// clang/lib/AST/NocturneMangle.cpp (§5.3).
  std::vector<SplitType> Substitutions;

  struct DepthGuard {
    size_t &Depth;
    bool Ok;

    explicit DepthGuard(size_t &D) : Depth(D), Ok(D < MaxRecursionDepth) {
      if (Ok)
        ++Depth;
    }

    ~DepthGuard() {
      if (Ok)
        --Depth;
    }
  };

  static bool isDigit(char C) { return C >= '0' && C <= '9'; }
  static bool isPosDigit(char C) { return C >= '1' && C <= '9'; }
  static bool isHexDigit(char C) {
    return isDigit(C) || (C >= 'a' && C <= 'f') || (C >= 'A' && C <= 'F');
  }
  static bool isLowerAlpha(char C) { return C >= 'a' && C <= 'z'; }
  static bool isWordChar(char C) {
    return isLowerAlpha(C) || isDigit(C) || C == '_';
  }

  bool eof() const { return Pos >= Input.size(); }

  char peek(size_t Offset = 0) const {
    if (Pos + Offset >= Input.size())
      return '\0';
    return Input[Pos + Offset];
  }

  bool startsWithAt(size_t P, std::string_view Prefix) const {
    return P <= Input.size() && Input.size() - P >= Prefix.size() &&
           Input.substr(P, Prefix.size()) == Prefix;
  }

  bool startsWith(std::string_view Prefix) const {
    return startsWithAt(Pos, Prefix);
  }

  /// True iff `Input[P]` is `.` starting another `path_seg` (and NOT an
  /// `lval_seg`-only suffix `.@base(`, `.@vbase(`, or `.@f(`).
  bool isPathSegDotAt(size_t P) const {
    if (P >= Input.size() || Input[P] != '.')
      return false;
    if (startsWithAt(P + 1, "@base(") || startsWithAt(P + 1, "@vbase(") ||
        startsWithAt(P + 1, "@f("))
      return false;
    return true;
  }

  bool consume(char C) {
    if (Pos >= Input.size() || Input[Pos] != C)
      return false;
    ++Pos;
    return true;
  }

  bool consume(std::string_view Prefix) {
    if (!startsWith(Prefix))
      return false;
    Pos += Prefix.size();
    return true;
  }

  bool checkSize(const std::string &S) const {
    return S.size() <= MaxOutputSize;
  }

  bool checkSplitSize(const SplitType &T) const {
    return T.Left.size() <= MaxOutputSize &&
           T.Right.size() <= MaxOutputSize - T.Left.size();
  }

  bool addSubst(const SplitType &T) {
    if (Substitutions.size() >= MaxSubstitutions || !checkSplitSize(T))
      return false;
    Substitutions.push_back(T);
    return true;
  }

  bool addSubst(const std::string &S) {
    if (Substitutions.size() >= MaxSubstitutions || !checkSize(S))
      return false;
    Substitutions.push_back(SplitType{S, {}, false});
    return true;
  }

  //===--------------------------------------------------------------------===//
  // Low-level lexical primitives (§5.1)
  //===--------------------------------------------------------------------===//

  bool parseWord(std::string_view &Word) {
    size_t Start = Pos;
    while (!eof() && isWordChar(peek()))
      ++Pos;
    if (Pos == Start)
      return false;
    Word = Input.substr(Start, Pos - Start);
    return true;
  }

  bool parseUnsignedStr(std::string &Out) {
    if (eof() || !isDigit(peek()))
      return false;
    size_t Start = Pos;
    while (!eof() && isDigit(peek()))
      ++Pos;
    Out.append(Input.substr(Start, Pos - Start));
    return checkSize(Out);
  }

  bool parseUnsignedVal(size_t &Val) {
    if (eof() || !isDigit(peek()))
      return false;
    size_t Accum = 0;
    while (!eof() && isDigit(peek())) {
      size_t D = static_cast<size_t>(Input[Pos] - '0');
      if (Accum > (std::numeric_limits<size_t>::max() - D) / 10)
        return false;
      Accum = Accum * 10 + D;
      ++Pos;
    }
    Val = Accum;
    return true;
  }

  bool parseSignedStr(std::string &Out) {
    if (consume('-'))
      Out.push_back('-');
    return parseUnsignedStr(Out);
  }

  bool parseHexU64(std::string &Out) {
    size_t Start = Pos;
    while (!eof() && isHexDigit(peek()))
      ++Pos;
    size_t Len = Pos - Start;
    if (Len == 0 || Len > 16)
      return false;
    Out.append(Input.substr(Start, Len));
    return checkSize(Out);
  }

  /// Parses `ident := pos_uint ":" <exact pos_uint UTF-8 bytes>` with strict
  /// overflow and bounds checks.
  bool parseIdent(std::string &Out) {
    if (eof() || !isPosDigit(peek()))
      return false;

    size_t Len = 0;
    size_t Remaining = Input.size() - Pos;
    while (!eof() && isDigit(peek())) {
      size_t D = static_cast<size_t>(Input[Pos] - '0');
      if (Len > (Remaining - D) / 10)
        return false;
      Len = Len * 10 + D;
      ++Pos;
    }

    if (Len == 0 || !consume(':'))
      return false;

    if (Len > Input.size() - Pos)
      return false;

    std::string_view Bytes = Input.substr(Pos, Len);
    // Reject embedded NUL bytes because the C return value is NUL-terminated.
    if (Bytes.find('\0') != std::string_view::npos)
      return false;

    if (Out.size() + Bytes.size() > MaxOutputSize)
      return false;

    Out.append(Bytes);
    Pos += Len;
    return true;
  }

  bool parseBackref(SplitType &Out) {
    if (!consume('#'))
      return false;
    size_t Index = 0;
    if (!parseUnsignedVal(Index))
      return false;
    if (Index >= Substitutions.size())
      return false;
    Out = Substitutions[Index];
    return checkSplitSize(Out);
  }

  /// Extracts the unqualified base name (without `<...>`) from the last
  /// `::`-separated component of a qualified path (for `@ctor` / `@dtor`).
  static std::string extractUnqualifiedBaseName(const std::string &Qualified) {
    int AngleDepth = 0;
    int ParenDepth = 0;
    size_t LastSep = std::string::npos;
    for (size_t I = Qualified.size(); I > 0; --I) {
      char C = Qualified[I - 1];
      if (C == '>')
        ++AngleDepth;
      else if (C == '<' && AngleDepth > 0)
        --AngleDepth;
      else if (C == ')')
        ++ParenDepth;
      else if (C == '(' && ParenDepth > 0)
        --ParenDepth;
      else if (AngleDepth == 0 && ParenDepth == 0 && C == ':' && I >= 2 &&
               Qualified[I - 2] == ':') {
        LastSep = I;
        break;
      }
    }

    std::string_view Tail =
        (LastSep == std::string::npos)
            ? std::string_view(Qualified)
            : std::string_view(Qualified).substr(LastSep);

    size_t LT = Tail.find('<');
    if (LT != std::string_view::npos)
      Tail = Tail.substr(0, LT);
    return std::string(Tail);
  }

  /// Scans past a balanced `<tpl_args>` starting at `LT_Pos` (`Input[LT_Pos] ==
  /// '<'`), skipping length-prefixed `ident` bytes verbatim, `f:<hex>[:<hex>]`
  /// float literals, and `->` arrows, and returns true iff the matching `>` is
  /// immediately followed by `.`.
  bool isTemplateFollowedByDot(size_t LT_Pos) const {
    if (LT_Pos >= Input.size() || Input[LT_Pos] != '<')
      return false;

    size_t P = LT_Pos;
    int AngleDepth = 0;
    while (P < Input.size()) {
      char C = Input[P];
      if (C == '-' && P + 1 < Input.size() && Input[P + 1] == '>') {
        P += 2;
        continue;
      }
      // Skip `f:<hex_u64>[:<hex_u64>]` value_lit so hex digits followed by `:`
      // are never confused with a length-prefixed `ident`.
      if (C == 'f' && P + 1 < Input.size() && Input[P + 1] == ':') {
        char Prev = (P > 0) ? Input[P - 1] : '\0';
        if (Prev == ',' || Prev == '(' || Prev == ':') {
          P += 2;
          while (P < Input.size() && isHexDigit(Input[P]))
            ++P;
          if (P < Input.size() && Input[P] == ':') {
            ++P;
            while (P < Input.size() && isHexDigit(Input[P]))
              ++P;
          }
          continue;
        }
      }
      if (isPosDigit(C)) {
        char Prev = (P > 0) ? Input[P - 1] : '\0';
        bool AtIdentStart = (Prev == '.' || Prev == '(' || Prev == ',' ||
                             Prev == '<' || Prev == ':' || Prev == '+' ||
                             Prev == '-');
        size_t NumStart = P;
        size_t Len = 0;
        bool Overflow = false;
        size_t Rem = Input.size() - P;
        while (P < Input.size() && isDigit(Input[P])) {
          size_t D = static_cast<size_t>(Input[P] - '0');
          if (Len > (Rem - D) / 10) {
            Overflow = true;
            break;
          }
          Len = Len * 10 + D;
          ++P;
        }
        if (AtIdentStart && !Overflow && P < Input.size() && Input[P] == ':') {
          ++P; // skip ':'
          if (Len > Input.size() - P)
            return false;
          P += Len;
        } else if (Overflow) {
          P = NumStart + 1;
        }
        continue;
      }
      if (C == '<') {
        ++AngleDepth;
        ++P;
        continue;
      }
      if (C == '>') {
        --AngleDepth;
        ++P;
        if (AngleDepth == 0)
          return isPathSegDotAt(P);
        continue;
      }
      ++P;
    }
    return false;
  }

  //===--------------------------------------------------------------------===//
  // §5.2 Primitive types, operators, unary_op, binary_op, casts, size traits
  //===--------------------------------------------------------------------===//

  static std::string_view mapPrimitiveType(std::string_view S) {
    if (S == "void")   return "void";
    if (S == "bool")   return "bool";
    if (S == "char")   return "char";
    if (S == "s8")     return "signed char";
    if (S == "u8")     return "unsigned char";
    if (S == "i16")    return "short";
    if (S == "u16")    return "unsigned short";
    if (S == "i32")    return "__int32";
    if (S == "u32")    return "unsigned __int32";
    if (S == "i64")    return "int";
    if (S == "u64")    return "unsigned int";
    if (S == "long")   return "long";
    if (S == "ulong")  return "unsigned long";
    if (S == "llong")  return "long long";
    if (S == "ullong") return "unsigned long long";
    if (S == "i128")   return "__int128";
    if (S == "u128")   return "unsigned __int128";
    if (S == "wchar")  return "wchar_t";
    if (S == "c8")     return "char8_t";
    if (S == "c16")    return "char16_t";
    if (S == "c32")    return "char32_t";
    if (S == "f16")    return "_Float16";
    if (S == "bf16")   return "__bf16";
    if (S == "f32")    return "float";
    if (S == "f64")    return "double";
    if (S == "ldbl")   return "long double";
    if (S == "null_t")  return "nullptr_t";
    if (S == "auto_t")  return "auto";
    if (S == "dauto_t") return "decltype(auto)";
    return {};
  }

  static std::string_view mapOperator(std::string_view Op) {
    if (Op == "new")     return "operator new";
    if (Op == "new_arr") return "operator new[]";
    if (Op == "del")     return "operator delete";
    if (Op == "del_arr") return "operator delete[]";
    if (Op == "add" || Op == "pos")     return "operator+";
    if (Op == "sub" || Op == "neg")     return "operator-";
    if (Op == "mul" || Op == "deref")   return "operator*";
    if (Op == "div")     return "operator/";
    if (Op == "mod")     return "operator%";
    if (Op == "bitand" || Op == "addr") return "operator&";
    if (Op == "bitor")   return "operator|";
    if (Op == "bitxor")  return "operator^";
    if (Op == "bitnot")  return "operator~";
    if (Op == "not")     return "operator!";
    if (Op == "assign")  return "operator=";
    if (Op == "add_eq")  return "operator+=";
    if (Op == "sub_eq")  return "operator-=";
    if (Op == "mul_eq")  return "operator*=";
    if (Op == "div_eq")  return "operator/=";
    if (Op == "mod_eq")  return "operator%=";
    if (Op == "and_eq")  return "operator&=";
    if (Op == "or_eq")   return "operator|=";
    if (Op == "xor_eq")  return "operator^=";
    if (Op == "shl_eq")  return "operator<<=";
    if (Op == "shr_eq")  return "operator>>=";
    if (Op == "lt")      return "operator<";
    if (Op == "gt")      return "operator>";
    if (Op == "eq")      return "operator==";
    if (Op == "ne")      return "operator!=";
    if (Op == "le")      return "operator<=";
    if (Op == "ge")      return "operator>=";
    if (Op == "cmp")     return "operator<=>";
    if (Op == "shl")     return "operator<<";
    if (Op == "shr")     return "operator>>";
    if (Op == "and")     return "operator&&";
    if (Op == "or")      return "operator||";
    if (Op == "inc")     return "operator++";
    if (Op == "dec")     return "operator--";
    if (Op == "comma")   return "operator,";
    if (Op == "memptr")  return "operator->*";
    if (Op == "arrow")   return "operator->";
    if (Op == "call")    return "operator()";
    if (Op == "index")   return "operator[]";
    if (Op == "await")   return "operator co_await";
    if (Op == "cond")    return "operator?";
    return {};
  }

  static bool formatUnaryOp(std::string_view Op, const std::string &Sub,
                            std::string &Out) {
    if (Op == "postinc") { Out += "(" + Sub + "++)"; return true; }
    if (Op == "postdec") { Out += "(" + Sub + "--)"; return true; }
    if (Op == "preinc")  { Out += "(++" + Sub + ")"; return true; }
    if (Op == "predec")  { Out += "(--" + Sub + ")"; return true; }
    if (Op == "addr")    { Out += "(&" + Sub + ")"; return true; }
    if (Op == "deref")   { Out += "(*" + Sub + ")"; return true; }
    if (Op == "pos")     { Out += "(+" + Sub + ")"; return true; }
    if (Op == "neg")     { Out += "(-" + Sub + ")"; return true; }
    if (Op == "bitnot")  { Out += "(~" + Sub + ")"; return true; }
    if (Op == "not")     { Out += "(!" + Sub + ")"; return true; }
    if (Op == "real")    { Out += "(__real " + Sub + ")"; return true; }
    if (Op == "imag")    { Out += "(__imag " + Sub + ")"; return true; }
    if (Op == "ext")     { Out += "(__extension__ " + Sub + ")"; return true; }
    if (Op == "coawait") { Out += "(co_await " + Sub + ")"; return true; }
    return false;
  }

  static std::string_view mapBinaryOp(std::string_view Op) {
    if (Op == "ptrmem_d") return ".*";
    if (Op == "ptrmem_i") return "->*";
    if (Op == "mul")      return "*";
    if (Op == "div")      return "/";
    if (Op == "mod")      return "%";
    if (Op == "add")      return "+";
    if (Op == "sub")      return "-";
    if (Op == "shl")      return "<<";
    if (Op == "shr")      return ">>";
    if (Op == "cmp")      return "<=>";
    if (Op == "lt")       return "<";
    if (Op == "gt")       return ">";
    if (Op == "le")       return "<=";
    if (Op == "ge")       return ">=";
    if (Op == "eq")       return "==";
    if (Op == "ne")       return "!=";
    if (Op == "bitand")   return "&";
    if (Op == "bitxor")   return "^";
    if (Op == "bitor")    return "|";
    if (Op == "and")      return "&&";
    if (Op == "or")       return "||";
    if (Op == "assign")   return "=";
    if (Op == "mul_eq")   return "*=";
    if (Op == "div_eq")   return "/=";
    if (Op == "mod_eq")   return "%=";
    if (Op == "add_eq")   return "+=";
    if (Op == "sub_eq")   return "-=";
    if (Op == "shl_eq")   return "<<=";
    if (Op == "shr_eq")   return ">>=";
    if (Op == "and_eq")   return "&=";
    if (Op == "xor_eq")   return "^=";
    if (Op == "or_eq")    return "|=";
    if (Op == "comma")    return ",";
    return {};
  }

  static std::string_view mapSizeTrait(std::string_view TK) {
    if (TK == "sizeof")       return "sizeof";
    if (TK == "alignof")      return "alignof";
    if (TK == "pref_alignof") return "__alignof";
    if (TK == "datasizeof")   return "__datasizeof";
    if (TK == "vec_step")     return "vec_step";
    return {};
  }

  //===--------------------------------------------------------------------===//
  // Declarator / qualifier formatting helpers
  //===--------------------------------------------------------------------===//

  static bool endsWithOpenDeclarator(const std::string &S) {
    if (S.size() >= 2 && S[S.size() - 2] == '(' &&
        (S.back() == '*' || S.back() == '&'))
      return true;
    if (S.size() >= 3 && S.compare(S.size() - 3, 3, "(&&") == 0)
      return true;
    return false;
  }

  static void applySingleQual(SplitType &T, std::string_view Qual) {
    if (T.Right.empty()) {
      if (T.SuffixQual) {
        T.Left.push_back(' ');
        T.Left.append(Qual);
      } else {
        T.Left = std::string(Qual) + " " + T.Left;
      }
    } else if (T.Right[0] == '[') {
      if (T.SuffixQual) {
        T.Left.push_back(' ');
        T.Left.append(Qual);
      } else {
        T.Left = std::string(Qual) + " " + T.Left;
      }
    } else if (T.Right[0] == ')') {
      T.Left.push_back(' ');
      T.Left.append(Qual);
    } else {
      T.Right.push_back(' ');
      T.Right.append(Qual);
    }
  }

  static void applyDeclaratorOp(SplitType &T, std::string_view Op) {
    if (T.Right.empty()) {
      if (Op.size() > 2 && !T.Left.empty() && T.Left.back() != ' ' &&
          T.Left.back() != '(')
        T.Left.push_back(' ');
      T.Left.append(Op);
      T.SuffixQual = true;
    } else if (T.Right[0] == '(' || T.Right[0] == '[') {
      if (!T.Left.empty() && T.Left.back() != ' ' && T.Left.back() != '(' &&
          !endsWithOpenDeclarator(T.Left))
        T.Left.push_back(' ');
      T.Left.push_back('(');
      T.Left.append(Op);
      T.Right.insert(T.Right.begin(), ')');
      T.SuffixQual = true;
    } else {
      if (Op.size() > 2 && !T.Left.empty() && T.Left.back() != ' ' &&
          T.Left.back() != '(')
        T.Left.push_back(' ');
      T.Left.append(Op);
      T.SuffixQual = true;
    }
  }

  static std::string formatValueTemplateArg(const std::string &TypeStr,
                                            const std::string &ValStr) {
    if (TypeStr == "nullptr_t") {
      if (ValStr == "0" || ValStr == "null" || ValStr == "nullptr")
        return "nullptr";
    }
    if (ValStr == "null" || ValStr == "nullptr")
      return "(" + TypeStr + ")nullptr";
    if (TypeStr == "bool") {
      if (ValStr == "0" || ValStr == "false")
        return "false";
      if (ValStr == "1" || ValStr == "true")
        return "true";
    } else if (TypeStr == "int") {
      return ValStr;
    } else if (TypeStr == "unsigned int") {
      return ValStr + "u";
    } else if (TypeStr == "long") {
      return ValStr + "l";
    } else if (TypeStr == "unsigned long") {
      return ValStr + "ul";
    } else if (TypeStr == "long long") {
      return ValStr + "ll";
    } else if (TypeStr == "unsigned long long") {
      return ValStr + "ull";
    }
    if (!ValStr.empty() &&
        (ValStr[0] == '&' || ValStr[0] == '{' || ValStr[0] == '"'))
      return ValStr;
    return "(" + TypeStr + ")" + ValStr;
  }

  //===--------------------------------------------------------------------===//
  // Expressions (`expr := "@e(" expr_body ")"`) & `value_lit` (§5.1)
  //===--------------------------------------------------------------------===//

  bool parseFieldRef(std::string &Out) {
    if (consume("@f(")) {
      std::string Idx;
      if (!parseUnsignedStr(Idx) || !consume(')'))
        return false;
      Out += "(anon field #" + Idx + ")";
      return checkSize(Out);
    }
    return parseIdent(Out);
  }

  bool parseLValBase(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok || eof())
      return false;

    if (consume("@val(")) {
      std::string TyStr, ValStr;
      if (!parseTypeStr(TyStr) || !consume(',') || !parseValueLit(ValStr) ||
          !consume(')'))
        return false;
      Out += "&" + formatValueTemplateArg(TyStr, ValStr);
      return checkSize(Out);
    }
    if (consume("@s:")) {
      return parseIdent(Out);
    }
    if (consume("@tinfo(")) {
      std::string TyStr;
      if (!parseTypeStr(TyStr) || !consume(')'))
        return false;
      Out += "&typeid(" + TyStr + ")";
      return checkSize(Out);
    }
    std::string Target;
    PathInfo Dummy;
    if (!parsePath(Target, /*IsTypePath=*/false, Dummy))
      return false;
    Out += "&" + Target;
    return checkSize(Out);
  }

  bool parseLValSegs(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;

    while (!eof()) {
      if (consume(".@base(")) {
        std::string BasePath;
        PathInfo Dummy;
        if (!parsePath(BasePath, /*IsTypePath=*/true, Dummy) || !consume(')'))
          return false;
        Out += ".base<" + BasePath + ">";
      } else if (consume(".@vbase(")) {
        std::string BasePath;
        PathInfo Dummy;
        if (!parsePath(BasePath, /*IsTypePath=*/true, Dummy) || !consume(')'))
          return false;
        Out += ".vbase<" + BasePath + ">";
      } else if (consume('.')) {
        std::string Field;
        if (!parseFieldRef(Field))
          return false;
        Out += "." + Field;
      } else if (consume('[')) {
        std::string Idx;
        if (!parseUnsignedStr(Idx) || !consume(']'))
          return false;
        Out += "[" + Idx + "]";
      } else if (consume("+off(")) {
        std::string Off;
        if (!parseSignedStr(Off) || !consume(')'))
          return false;
        Out += " + " + Off;
      } else {
        break;
      }
      if (!checkSize(Out))
        return false;
    }
    return true;
  }

  bool parseExprList(std::string &Out) {
    if (!consume('('))
      return false;
    bool First = true;
    while (!eof() && peek() != ')') {
      if (!First) {
        if (!consume(','))
          return false;
        Out += ", ";
      }
      First = false;
      if (!parseExpr(Out))
        return false;
    }
    if (!consume(')'))
      return false;
    return checkSize(Out);
  }

  bool parseMemberName(std::string &Out) {
    if (isPosDigit(peek()))
      return parseIdent(Out);
    if (consume("@op:")) {
      std::string_view Op;
      if (!parseWord(Op))
        return false;
      std::string_view Mapped = mapOperator(Op);
      if (Mapped.empty())
        return false;
      Out.append(Mapped);
      return checkSize(Out);
    }
    if (consume("@ctor")) {
      Out += "<ctor>";
      return checkSize(Out);
    }
    if (consume("@dtor")) {
      Out += "<dtor>";
      return checkSize(Out);
    }
    if (consume("@conv<")) {
      std::string Ty;
      if (!parseTypeStr(Ty) || !consume('>'))
        return false;
      Out += "operator " + Ty;
      return checkSize(Out);
    }
    if (consume("@lit:")) {
      std::string Id;
      if (!parseIdent(Id))
        return false;
      Out += "operator\"\"" + Id;
      return checkSize(Out);
    }
    if (consume("@guide")) {
      Out += "<deduction guide>";
      return checkSize(Out);
    }
    return false;
  }

  bool parseReqItem(std::string &Out) {
    std::string_view Kind;
    if (!parseWord(Kind) || !consume(','))
      return false;

    if (Kind == "simple") {
      std::string E;
      if (!parseExpr(E))
        return false;
      Out += E + ";";
      return checkSize(Out);
    }
    if (Kind == "type") {
      std::string Ty;
      if (!parseTypeStr(Ty))
        return false;
      Out += "typename " + Ty + ";";
      return checkSize(Out);
    }
    if (Kind == "compound") {
      bool Noexc = false;
      if (consume("noexc,")) {
        Noexc = true;
      } else if (!consume("0,")) {
        return false;
      }
      std::string E;
      if (!parseExpr(E))
        return false;
      Out += "{ " + E + " }";
      if (Noexc)
        Out += " noexcept";
      // Optional return-type constraint: `decl_path [ tpl_args ]` starts with
      // `1..9`, `#`, or `@`, whereas the next `req_item` starts with a
      // lowercase ASCII keyword (`simple`/`type`/`compound`/`nested`).
      if (peek() == ',' && !isLowerAlpha(peek(1))) {
        ++Pos; // consume ','
        std::string Constraint;
        PathInfo Dummy;
        if (!parsePath(Constraint, /*IsTypePath=*/false, Dummy))
          return false;
        Out += " -> " + Constraint;
      }
      Out.push_back(';');
      return checkSize(Out);
    }
    if (Kind == "nested") {
      std::string E;
      if (!parseExpr(E))
        return false;
      Out += "requires " + E + ";";
      return checkSize(Out);
    }
    return false;
  }

  bool parseExpr(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok || !consume("@e("))
      return false;

    std::string_view Kind;
    if (!parseWord(Kind))
      return false;

    if (Kind == "null") {
      if (!consume(')'))
        return false;
      Out += "nullptr";
      return checkSize(Out);
    }

    if (Kind == "this") {
      if (!consume(')'))
        return false;
      Out += "this";
      return checkSize(Out);
    }

    if (Kind == "bool") {
      if (!consume(','))
        return false;
      if (consume("true)")) {
        Out += "true";
        return checkSize(Out);
      }
      if (consume("false)")) {
        Out += "false";
        return checkSize(Out);
      }
      return false;
    }

    if (Kind == "int") {
      std::string Ty, Val;
      if (!consume(',') || !parseTypeStr(Ty) || !consume(',') ||
          !parseSignedStr(Val) || !consume(')'))
        return false;
      Out += formatValueTemplateArg(Ty, Val);
      return checkSize(Out);
    }

    if (Kind == "flt") {
      std::string Ty, Hex;
      if (!consume(',') || !parseTypeStr(Ty) || !consume(',') ||
          !parseHexU64(Hex))
        return false;
      if (consume(',')) {
        Hex.push_back(':');
        if (!parseHexU64(Hex))
          return false;
      }
      if (!consume(')'))
        return false;
      Out += "(" + Ty + ")0x" + Hex;
      return checkSize(Out);
    }

    if (Kind == "str") {
      std::string S;
      if (!consume(',') || !parseIdent(S) || !consume(')'))
        return false;
      Out += S;
      return checkSize(Out);
    }

    if (Kind == "nttp") {
      std::string D, I;
      if (!consume(',') || !parseUnsignedStr(D) || !consume(',') ||
          !parseUnsignedStr(I) || !consume(')'))
        return false;
      Out += "V" + D + "_" + I;
      return checkSize(Out);
    }

    if (Kind == "nttppack") {
      std::string D, I, PackArg;
      if (!consume(',') || !parseUnsignedStr(D) || !consume(',') ||
          !parseUnsignedStr(I) || !consume(',') ||
          !parseTemplateArg(PackArg) || !consume(')'))
        return false;
      Out += "V" + D + "_" + I + "{" + PackArg + "}";
      return checkSize(Out);
    }

    if (Kind == "parm") {
      std::string D, I;
      if (!consume(',') || !parseUnsignedStr(D) || !consume(',') ||
          !parseUnsignedStr(I) || !consume(')'))
        return false;
      Out += "p" + D + "_" + I;
      return checkSize(Out);
    }

    if (Kind == "rparm") {
      std::string D, I;
      if (!consume(',') || !parseUnsignedStr(D) || !consume(',') ||
          !parseUnsignedStr(I) || !consume(')'))
        return false;
      Out += "rp" + D + "_" + I;
      return checkSize(Out);
    }

    if (Kind == "fpack") {
      std::string D, I;
      if (!consume(',') || !parseUnsignedStr(D) || !consume(',') ||
          !parseUnsignedStr(I) || !consume(')'))
        return false;
      Out += "p" + D + "_" + I;
      return checkSize(Out);
    }

    if (Kind == "ref") {
      std::string Ref;
      if (!consume(',') || !parseEntity(Ref) || !consume(')'))
        return false;
      Out += Ref;
      return checkSize(Out);
    }

    if (Kind == "uop") {
      std::string_view Op;
      std::string Sub;
      if (!consume(',') || !parseWord(Op) || !consume(',') ||
          !parseExpr(Sub) || !consume(')'))
        return false;
      if (!formatUnaryOp(Op, Sub, Out))
        return false;
      return checkSize(Out);
    }

    if (Kind == "bop") {
      std::string_view Op;
      std::string LHS, RHS;
      if (!consume(',') || !parseWord(Op) || !consume(',') ||
          !parseExpr(LHS) || !consume(',') || !parseExpr(RHS) ||
          !consume(')'))
        return false;
      std::string_view Sym = mapBinaryOp(Op);
      if (Sym.empty())
        return false;
      Out += "(" + LHS + " ";
      Out.append(Sym);
      Out += " " + RHS + ")";
      return checkSize(Out);
    }

    if (Kind == "cond") {
      std::string C, T, F;
      if (!consume(',') || !parseExpr(C) || !consume(',') || !parseExpr(T) ||
          !consume(',') || !parseExpr(F) || !consume(')'))
        return false;
      Out += "(" + C + " ? " + T + " : " + F + ")";
      return checkSize(Out);
    }

    if (Kind == "call") {
      std::string Callee;
      if (!consume(',') || !parseExpr(Callee))
        return false;
      std::string Args;
      bool First = true;
      while (consume(',')) {
        if (!First)
          Args += ", ";
        First = false;
        if (!parseExpr(Args))
          return false;
      }
      if (!consume(')'))
        return false;
      Out += Callee + "(" + Args + ")";
      return checkSize(Out);
    }

    if (Kind == "idx") {
      std::string Base, Idx;
      if (!consume(',') || !parseExpr(Base) || !consume(',') ||
          !parseExpr(Idx) || !consume(')'))
        return false;
      Out += Base + "[" + Idx + "]";
      return checkSize(Out);
    }

    if (Kind == "packidx") {
      std::string Pack, Idx;
      if (!consume(',') || !parseExpr(Pack) || !consume(',') ||
          !parseExpr(Idx) || !consume(')'))
        return false;
      Out += Pack + "...[" + Idx + "]";
      return checkSize(Out);
    }

    if (Kind == "cast") {
      std::string_view CK;
      std::string Ty, Sub;
      if (!consume(',') || !parseWord(CK) || !consume(',') ||
          !parseTypeStr(Ty) || !consume(',') || !parseExpr(Sub) ||
          !consume(')'))
        return false;
      if (CK == "static")
        Out += "static_cast<" + Ty + ">(" + Sub + ")";
      else if (CK == "const")
        Out += "const_cast<" + Ty + ">(" + Sub + ")";
      else if (CK == "reint")
        Out += "reinterpret_cast<" + Ty + ">(" + Sub + ")";
      else if (CK == "dyn")
        Out += "dynamic_cast<" + Ty + ">(" + Sub + ")";
      else if (CK == "c")
        Out += "(" + Ty + ")(" + Sub + ")";
      else if (CK == "func")
        Out += Ty + "(" + Sub + ")";
      else
        return false;
      return checkSize(Out);
    }

    if (Kind == "trait") {
      std::string_view TK;
      if (!consume(',') || !parseWord(TK) || !consume(','))
        return false;
      std::string_view TraitStr = mapSizeTrait(TK);
      if (TraitStr.empty())
        return false;
      std::string Arg;
      if (startsWith("@e(")) {
        if (!parseExpr(Arg))
          return false;
      } else {
        if (!parseTypeStr(Arg))
          return false;
      }
      if (!consume(')'))
        return false;
      Out.append(TraitStr);
      Out += "(" + Arg + ")";
      return checkSize(Out);
    }

    if (Kind == "packlen") {
      std::string D, I;
      if (!consume(',') || !parseUnsignedStr(D) || !consume(',') ||
          !parseUnsignedStr(I) || !consume(')'))
        return false;
      Out += "sizeof...(P" + D + "_" + I + ")";
      return checkSize(Out);
    }

    if (Kind == "mem") {
      std::string_view Access;
      std::string Base, Mem;
      if (!consume(',') || !parseWord(Access) || !consume(',') ||
          !parseExpr(Base) || !consume(',') || !parseMemberName(Mem))
        return false;
      if (peek() == '<') {
        std::string Args;
        if (!parseTemplateArgs(Args))
          return false;
        Mem += Args;
      }
      if (!consume(')'))
        return false;
      if (Access == "dot")
        Out += Base + "." + Mem;
      else if (Access == "arrow")
        Out += Base + "->" + Mem;
      else
        return false;
      return checkSize(Out);
    }

    if (Kind == "dmem") {
      std::string_view Access;
      std::string Base, Target;
      PathInfo Dummy;
      if (!consume(',') || !parseWord(Access) || !consume(',') ||
          !parseExpr(Base) || !consume(',') ||
          !parsePath(Target, /*IsTypePath=*/true, Dummy) || !consume(')'))
        return false;
      if (Access == "dot")
        Out += Base + "." + Target;
      else if (Access == "arrow")
        Out += Base + "->" + Target;
      else
        return false;
      return checkSize(Out);
    }

    if (Kind == "pdtor") {
      std::string_view Access;
      std::string Base, Ty;
      if (!consume(',') || !parseWord(Access) || !consume(',') ||
          !parseExpr(Base) || !consume(',') || !parseTypeStr(Ty) ||
          !consume(')'))
        return false;
      if (Access == "dot")
        Out += Base + ".~" + Ty;
      else if (Access == "arrow")
        Out += Base + "->~" + Ty;
      else
        return false;
      return checkSize(Out);
    }

    if (Kind == "dref") {
      std::string Target;
      PathInfo Dummy;
      if (!consume(',') || !parsePath(Target, /*IsTypePath=*/true, Dummy) ||
          !consume(')'))
        return false;
      Out += Target;
      return checkSize(Out);
    }

    if (Kind == "ulookup") {
      std::string Target;
      PathInfo Dummy;
      if (!consume(',') || !parsePath(Target, /*IsTypePath=*/false, Dummy) ||
          !consume(')'))
        return false;
      Out += Target;
      return checkSize(Out);
    }

    if (Kind == "pexp") {
      std::string Pat;
      if (!consume(',') || !parseExpr(Pat) || !consume(')'))
        return false;
      Out += Pat + "...";
      return checkSize(Out);
    }

    if (Kind == "fold") {
      std::string_view Dir, Op;
      if (!consume(',') || !parseWord(Dir) || !consume(',') || !parseWord(Op) ||
          !consume(','))
        return false;
      std::string_view Sym = mapBinaryOp(Op);
      if (Sym.empty())
        return false;
      std::string E1;
      if (!parseExpr(E1))
        return false;
      if (Dir == "ul") {
        if (!consume(')'))
          return false;
        Out += "(... ";
        Out.append(Sym);
        Out += " " + E1 + ")";
      } else if (Dir == "ur") {
        if (!consume(')'))
          return false;
        Out += "(" + E1 + " ";
        Out.append(Sym);
        Out += " ...)";
      } else if (Dir == "bl" || Dir == "br") {
        std::string E2;
        if (!consume(',') || !parseExpr(E2) || !consume(')'))
          return false;
        Out += "(" + E1 + " ";
        Out.append(Sym);
        Out += " ... ";
        Out.append(Sym);
        Out += " " + E2 + ")";
      } else {
        return false;
      }
      return checkSize(Out);
    }

    if (Kind == "typeid") {
      if (!consume(','))
        return false;
      std::string Arg;
      if (startsWith("@e(")) {
        if (!parseExpr(Arg))
          return false;
      } else {
        if (!parseTypeStr(Arg))
          return false;
      }
      if (!consume(')'))
        return false;
      Out += "typeid(" + Arg + ")";
      return checkSize(Out);
    }

    if (Kind == "noexc") {
      std::string Sub;
      if (!consume(',') || !parseExpr(Sub) || !consume(')'))
        return false;
      Out += "noexcept(" + Sub + ")";
      return checkSize(Out);
    }

    if (Kind == "coawait") {
      std::string Sub;
      if (!consume(',') || !parseExpr(Sub) || !consume(')'))
        return false;
      Out += "(co_await " + Sub + ")";
      return checkSize(Out);
    }

    if (Kind == "coyield") {
      std::string Sub;
      if (!consume(',') || !parseExpr(Sub) || !consume(')'))
        return false;
      Out += "(co_yield " + Sub + ")";
      return checkSize(Out);
    }

    if (Kind == "lam") {
      std::string LamPath;
      PathInfo Dummy;
      if (!consume(',') || !parsePath(LamPath, /*IsTypePath=*/true, Dummy) ||
          !consume(')'))
        return false;
      Out += LamPath;
      return checkSize(Out);
    }

    if (Kind == "new") {
      bool IsArr = false;
      if (!consume(','))
        return false;
      if (consume("arr,")) {
        IsArr = true;
      } else if (!consume("1,")) {
        return false;
      }
      std::string Ty, SizeList, PlaceList, InitExpr;
      bool HasPlace = false;
      bool HasInit = false;
      if (!parseTypeStr(Ty) || !consume(',') || !parseExprList(SizeList))
        return false;
      if (consume(",place,")) {
        HasPlace = true;
        if (!parseExprList(PlaceList))
          return false;
      }
      if (consume(",init,")) {
        HasInit = true;
        if (!parseExpr(InitExpr))
          return false;
      }
      if (!consume(')'))
        return false;
      Out += "new";
      if (HasPlace)
        Out += "(" + PlaceList + ")";
      Out += " " + Ty;
      if (IsArr)
        Out += "[" + SizeList + "]";
      if (HasInit)
        Out += "(" + InitExpr + ")";
      return checkSize(Out);
    }

    if (Kind == "del") {
      bool IsArr = false;
      if (!consume(','))
        return false;
      if (consume("arr,")) {
        IsArr = true;
      } else if (!consume("1,")) {
        return false;
      }
      std::string Sub;
      if (!parseExpr(Sub) || !consume(')'))
        return false;
      Out += (IsArr ? "delete[] " : "delete ") + Sub;
      return checkSize(Out);
    }

    if (Kind == "throw") {
      if (consume(',')) {
        std::string Sub;
        if (!parseExpr(Sub) || !consume(')'))
          return false;
        Out += "throw " + Sub;
        return checkSize(Out);
      }
      if (!consume(')'))
        return false;
      Out += "throw";
      return checkSize(Out);
    }

    if (Kind == "init") {
      std::string Elems;
      bool First = true;
      while (consume(',')) {
        if (!First)
          Elems += ", ";
        First = false;
        if (!parseExpr(Elems))
          return false;
      }
      if (!consume(')'))
        return false;
      Out += "{" + Elems + "}";
      return checkSize(Out);
    }

    if (Kind == "desig") {
      std::string Field, Val;
      if (!consume(',') || !parseIdent(Field) || !consume(',') ||
          !parseExpr(Val) || !consume(')'))
        return false;
      Out += "." + Field + " = " + Val;
      return checkSize(Out);
    }

    if (Kind == "plist") {
      std::string Elems;
      bool First = true;
      while (consume(',')) {
        if (!First)
          Elems += ", ";
        First = false;
        if (!parseExpr(Elems))
          return false;
      }
      if (!consume(')'))
        return false;
      Out += "(" + Elems + ")";
      return checkSize(Out);
    }

    if (Kind == "ctor") {
      std::string Ty, Args;
      if (!consume(',') || !parseTypeStr(Ty))
        return false;
      bool First = true;
      while (consume(',')) {
        if (!First)
          Args += ", ";
        First = false;
        if (!parseExpr(Args))
          return false;
      }
      if (!consume(')'))
        return false;
      Out += Ty + "(" + Args + ")";
      return checkSize(Out);
    }

    if (Kind == "compound") {
      std::string Ty, Init;
      if (!consume(',') || !parseTypeStr(Ty) || !consume(',') ||
          !parseExpr(Init) || !consume(')'))
        return false;
      Out += "(" + Ty + ")" + Init;
      return checkSize(Out);
    }

    if (Kind == "concept") {
      std::string Concept, Args;
      PathInfo Dummy;
      if (!consume(',') || !parsePath(Concept, /*IsTypePath=*/false, Dummy) ||
          !consume(',') || !parseTemplateArgs(Args) || !consume(')'))
        return false;
      Out += Concept + Args;
      return checkSize(Out);
    }

    if (Kind == "reqexpr") {
      if (!consume(",("))
        return false;
      std::string Params;
      bool FirstParam = true;
      while (!eof() && peek() != ')') {
        if (!FirstParam) {
          if (!consume(','))
            return false;
          Params += ", ";
        }
        FirstParam = false;
        if (!parseTypeStr(Params))
          return false;
      }
      if (!consume(')'))
        return false;

      std::string Body;
      bool FirstReq = true;
      while (consume(',')) {
        if (!FirstReq)
          Body.push_back(' ');
        FirstReq = false;
        if (!parseReqItem(Body))
          return false;
      }
      if (FirstReq || !consume(')'))
        return false;

      Out += "requires";
      if (!Params.empty())
        Out += "(" + Params + ")";
      Out += " { " + Body + " }";
      return checkSize(Out);
    }

    if (Kind == "typetrait") {
      std::string Trait, Args;
      if (!consume(',') || !parseIdent(Trait))
        return false;
      bool First = true;
      while (consume(',')) {
        if (!First)
          Args += ", ";
        First = false;
        if (!parseTypeStr(Args))
          return false;
      }
      if (!consume(')'))
        return false;
      Out += Trait + "(" + Args + ")";
      return checkSize(Out);
    }

    if (Kind == "arrtrait") {
      std::string Trait, Ty;
      if (!consume(',') || !parseIdent(Trait) || !consume(',') ||
          !parseTypeStr(Ty) || !consume(')'))
        return false;
      Out += Trait + "(" + Ty + ")";
      return checkSize(Out);
    }

    if (Kind == "exprtrait") {
      std::string Trait, Sub;
      if (!consume(',') || !parseIdent(Trait) || !consume(',') ||
          !parseExpr(Sub) || !consume(')'))
        return false;
      Out += Trait + "(" + Sub + ")";
      return checkSize(Out);
    }

    if (Kind == "predef") {
      std::string Name;
      if (!consume(',') || !parseIdent(Name) || !consume(')'))
        return false;
      Out += Name;
      return checkSize(Out);
    }

    if (Kind == "srcloc") {
      std::string Builtin;
      if (!consume(',') || !parseIdent(Builtin) || !consume(')'))
        return false;
      Out += Builtin + "()";
      return checkSize(Out);
    }

    if (Kind == "offsetof") {
      std::string Ty, Segs;
      if (!consume(',') || !parseTypeStr(Ty) || !parseLValSegs(Segs) ||
          !consume(')'))
        return false;
      Out += "__builtin_offsetof(" + Ty;
      if (!Segs.empty()) {
        Out += ", ";
        if (Segs[0] == '.')
          Out.append(Segs.data() + 1, Segs.size() - 1);
        else
          Out += Segs;
      }
      Out.push_back(')');
      return checkSize(Out);
    }

    if (Kind == "vaarg") {
      std::string Ty, Sub;
      if (!consume(',') || !parseTypeStr(Ty) || !consume(',') ||
          !parseExpr(Sub) || !consume(')'))
        return false;
      Out += "__builtin_va_arg(" + Sub + ", " + Ty + ")";
      return checkSize(Out);
    }

    if (Kind == "atomic") {
      std::string Op, Args;
      if (!consume(',') || !parseIdent(Op))
        return false;
      bool First = true;
      while (consume(',')) {
        if (!First)
          Args += ", ";
        First = false;
        if (!parseExpr(Args))
          return false;
      }
      if (!consume(')'))
        return false;
      Out += Op + "(" + Args + ")";
      return checkSize(Out);
    }

    if (Kind == "vecconv") {
      std::string Ty, Sub;
      if (!consume(',') || !parseTypeStr(Ty) || !consume(',') ||
          !parseExpr(Sub) || !consume(')'))
        return false;
      Out += "__builtin_convertvector(" + Sub + ", " + Ty + ")";
      return checkSize(Out);
    }

    if (Kind == "vecshuf") {
      std::string V1, V2, Rest;
      if (!consume(',') || !parseExpr(V1) || !consume(',') || !parseExpr(V2))
        return false;
      while (consume(',')) {
        Rest += ", ";
        if (!parseExpr(Rest))
          return false;
      }
      if (!consume(')'))
        return false;
      Out += "__builtin_shufflevector(" + V1 + ", " + V2 + Rest + ")";
      return checkSize(Out);
    }

    return false;
  }

  bool parseValueLit(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok || eof())
      return false;

    if (consume("true")) {
      Out += "true";
      return checkSize(Out);
    }
    if (consume("false")) {
      Out += "false";
      return checkSize(Out);
    }
    if (consume("null")) {
      Out += "null";
      return checkSize(Out);
    }
    if (consume("f:")) {
      std::string Hex;
      if (!parseHexU64(Hex))
        return false;
      if (consume(':')) {
        Hex.push_back(':');
        if (!parseHexU64(Hex))
          return false;
      }
      Out += "0x" + Hex;
      return checkSize(Out);
    }
    if (consume("s:")) {
      return parseIdent(Out);
    }
    if (consume("ref:")) {
      if (!parseLValBase(Out))
        return false;
      if (!parseLValSegs(Out))
        return false;
      if (consume("@end"))
        Out += " + 1";
      return checkSize(Out);
    }
    if (consume("mptr:")) {
      if (consume("null")) {
        Out += "nullptr";
        return checkSize(Out);
      }
      std::string Target;
      PathInfo Dummy;
      if (!parsePath(Target, /*IsTypePath=*/false, Dummy))
        return false;
      Out += "&" + Target;
      if (consume("@path(")) {
        char Dir = peek();
        if (Dir != '+' && Dir != '-')
          return false;
        ++Pos;
        Out += (Dir == '+') ? " [derived path: " : " [base path: ";
        bool First = true;
        while (true) {
          if (!First) {
            if (!consume(','))
              return false;
            Out += ", ";
          }
          First = false;
          std::string ClassPath;
          PathInfo CDummy;
          if (!parsePath(ClassPath, /*IsTypePath=*/true, CDummy))
            return false;
          Out += ClassPath;
          if (peek() == ')')
            break;
        }
        if (!consume(')'))
          return false;
        Out.push_back(']');
      }
      return checkSize(Out);
    }
    if (consume("arr(")) {
      std::string Total;
      if (!parseUnsignedStr(Total))
        return false;
      (void)Total;
      Out.push_back('{');
      bool First = true;
      while (consume(',')) {
        if (!First)
          Out += ", ";
        First = false;
        if (consume("fill:")) {
          Out += "...";
          if (!parseValueLit(Out))
            return false;
          break;
        }
        if (!parseValueLit(Out))
          return false;
      }
      if (!consume(')'))
        return false;
      Out.push_back('}');
      return checkSize(Out);
    }
    if (consume("rec(") || consume("vec(")) {
      Out.push_back('{');
      bool First = true;
      while (!eof() && peek() != ')') {
        if (!First) {
          if (!consume(','))
            return false;
          Out += ", ";
        }
        First = false;
        if (!parseValueLit(Out))
          return false;
      }
      if (!consume(')'))
        return false;
      Out.push_back('}');
      return checkSize(Out);
    }
    if (consume("uni(")) {
      if (consume("none)")) {
        Out += "{}";
        return checkSize(Out);
      }
      std::string Field, Val;
      if (!parseFieldRef(Field) || !consume(',') || !parseValueLit(Val) ||
          !consume(')'))
        return false;
      Out += "{." + Field + " = " + Val + "}";
      return checkSize(Out);
    }
    if (consume("cpx(")) {
      std::string Re, Im;
      if (!parseValueLit(Re) || !consume(',') || !parseValueLit(Im) ||
          !consume(')'))
        return false;
      Out += "{" + Re + ", " + Im + "}";
      return checkSize(Out);
    }

    return parseSignedStr(Out);
  }

  //===--------------------------------------------------------------------===//
  // Template arguments (§5.1)
  //===--------------------------------------------------------------------===//

  bool parseTemplateArg(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok || eof())
      return false;

    if (consume("@val(")) {
      std::string TyStr, ValStr;
      if (!parseTypeStr(TyStr) || !consume(',') || !parseValueLit(ValStr) ||
          !consume(')'))
        return false;
      Out += formatValueTemplateArg(TyStr, ValStr);
      return checkSize(Out);
    }

    if (startsWith("@e("))
      return parseExpr(Out);

    if (consume("@pack(")) {
      bool First = true;
      while (!eof() && peek() != ')') {
        if (!First) {
          if (!consume(','))
            return false;
          Out += ", ";
        }
        First = false;
        if (!parseTemplateArg(Out))
          return false;
      }
      if (!consume(')'))
        return false;
      return checkSize(Out);
    }

    if (consume("@tmpl(")) {
      PathInfo Dummy;
      if (!parsePath(Out, /*IsTypePath=*/false, Dummy) || !consume(')'))
        return false;
      return checkSize(Out);
    }

    if (consume("@ttp(")) {
      std::string D, I;
      if (!parseUnsignedStr(D) || !consume(',') || !parseUnsignedStr(I) ||
          !consume(')'))
        return false;
      Out += "TT" + D + "_" + I;
      return checkSize(Out);
    }

    return parseTypeStr(Out);
  }

  bool parseTemplateArgs(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok || !consume('<'))
      return false;

    Out.push_back('<');
    bool First = true;
    while (!eof() && peek() != '>') {
      if (!First) {
        if (!consume(','))
          return false;
        Out += ", ";
      }
      First = false;
      if (!parseTemplateArg(Out))
        return false;
    }
    if (!consume('>'))
      return false;
    Out.push_back('>');
    return checkSize(Out);
  }

  //===--------------------------------------------------------------------===//
  // Method qualifiers, parameter lists, and function signatures (§5.1)
  //===--------------------------------------------------------------------===//

  struct MethodQuals {
    bool IsConst = false;
    bool IsVolatile = false;
    bool IsRestrict = false;
    bool IsLValueRef = false;
    bool IsRValueRef = false;
    bool IsNoexcept = false;
    bool IsExplicitThis = false;
  };

  void parseMethodQuals(MethodQuals &MQ) {
    while (!eof()) {
      char C = peek();
      if (C == 'c') {
        MQ.IsConst = true;
        ++Pos;
      } else if (C == 'v') {
        MQ.IsVolatile = true;
        ++Pos;
      } else if (C == 'r') {
        MQ.IsRestrict = true;
        ++Pos;
      } else if (C == '&') {
        if (peek(1) == '&') {
          MQ.IsRValueRef = true;
          Pos += 2;
        } else {
          MQ.IsLValueRef = true;
          ++Pos;
        }
      } else if (C == 'n') {
        MQ.IsNoexcept = true;
        ++Pos;
      } else if (C == 't') {
        MQ.IsExplicitThis = true;
        ++Pos;
      } else {
        break;
      }
    }
  }

  static void appendMethodQuals(std::string &Out, const MethodQuals &MQ) {
    if (MQ.IsConst)
      Out += " const";
    if (MQ.IsVolatile)
      Out += " volatile";
    if (MQ.IsRestrict)
      Out += " restrict";
    if (MQ.IsLValueRef)
      Out += " &";
    if (MQ.IsRValueRef)
      Out += " &&";
    if (MQ.IsNoexcept)
      Out += " noexcept";
  }

  bool parseParamList(std::string &Params, bool IsExplicitThis) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;

    if (peek() == ')')
      return true;

    bool First = true;
    while (!eof() && peek() != ')') {
      if (!First) {
        if (!consume(','))
          return false;
        Params += ", ";
      }
      if (consume("...")) {
        Params += "...";
        break;
      }
      if (First && IsExplicitThis)
        Params += "this ";
      First = false;
      if (!parseTypeStr(Params))
        return false;
    }
    return checkSize(Params);
  }

  /// Parses `sig := "(" [ param_list ] ")" { mqual } [ "->" type ]`.
  bool parseSig(std::string &SigOut, bool &HasReturn, SplitType &RetOut) {
    DepthGuard DG(Depth);
    if (!DG.Ok || !consume('('))
      return false;

    std::string Params;
    if (!parseParamList(Params, /*IsExplicitThis=*/false))
      return false;
    if (!consume(')'))
      return false;

    MethodQuals MQ;
    parseMethodQuals(MQ);

    if (MQ.IsExplicitThis && !Params.empty())
      Params = "this " + Params;

    SigOut.push_back('(');
    SigOut += Params;
    SigOut.push_back(')');
    appendMethodQuals(SigOut, MQ);

    HasReturn = false;
    if (consume("->")) {
      HasReturn = true;
      if (!parseType(RetOut))
        return false;
    }
    return checkSize(SigOut);
  }

  //===--------------------------------------------------------------------===//
  // Types with bottom-up `#<k>` back-references (§5.2, §5.3)
  //===--------------------------------------------------------------------===//

  bool parseType(SplitType &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok || eof())
      return false;

    // 1. Back-reference (`#<uint>`): resolve without re-registering.
    if (peek() == '#')
      return parseBackref(Out);

    // 2. Pointer (`*type`).
    if (consume('*')) {
      if (!parseType(Out))
        return false;
      applyDeclaratorOp(Out, "*");
      return addSubst(Out);
    }

    // 3. RValue / LValue reference (`&&type` / `&type`).
    if (consume("&&")) {
      if (!parseType(Out))
        return false;
      applyDeclaratorOp(Out, "&&");
      return addSubst(Out);
    }
    if (consume('&')) {
      if (!parseType(Out))
        return false;
      applyDeclaratorOp(Out, "&");
      return addSubst(Out);
    }

    // 4. CVR qualifiers (`c:`, `v:`, `r:`), one layer per registration (§5.3).
    if (consume("c:")) {
      if (!parseType(Out))
        return false;
      applySingleQual(Out, "const");
      return addSubst(Out);
    }
    if (consume("v:")) {
      if (!parseType(Out))
        return false;
      applySingleQual(Out, "volatile");
      return addSubst(Out);
    }
    if (consume("r:")) {
      if (!parseType(Out))
        return false;
      applySingleQual(Out, "restrict");
      return addSubst(Out);
    }

    // 5. Arrays (§5.2): `[uint]T`, `[]T`, `[?]T`, `[expr]T`.
    if (consume('[')) {
      std::string SizeStr;
      if (consume(']')) {
        // Unbounded array T[].
      } else if (consume("?]")) {
        SizeStr = "*";
      } else if (startsWith("@e(")) {
        if (!parseExpr(SizeStr) || !consume(']'))
          return false;
      } else {
        if (!parseUnsignedStr(SizeStr) || !consume(']'))
          return false;
      }
      if (!parseType(Out))
        return false;
      Out.Right = "[" + SizeStr + "]" + Out.Right;
      return addSubst(Out);
    }

    // 6. Member pointer: `m(C,M)`.
    if (consume("m(")) {
      std::string ClassStr;
      if (!parseTypeStr(ClassStr) || !consume(',') || !parseType(Out) ||
          !consume(')'))
        return false;
      applyDeclaratorOp(Out, ClassStr + "::*");
      return addSubst(Out);
    }

    // 7. Function type: `f([param_list]){mqual}->R`.
    if (consume("f(")) {
      std::string Params;
      if (!parseParamList(Params, /*IsExplicitThis=*/false) || !consume(')'))
        return false;
      MethodQuals MQ;
      parseMethodQuals(MQ);
      if (!consume("->"))
        return false;
      SplitType Ret;
      if (!parseType(Ret))
        return false;
      std::string Sig = "(" + Params + ")";
      appendMethodQuals(Sig, MQ);
      Out.Left = std::move(Ret.Left);
      Out.Right = Sig + Ret.Right;
      Out.SuffixQual = false;
      return addSubst(Out);
    }

    // 8. Class / enum / dependent type: `t(type_path)`.
    //    `parsePath(..., IsTypePath=true)` already registers the final type
    //    prefix; do NOT double-register after `)`.
    if (consume("t(")) {
      std::string Path;
      PathInfo Dummy;
      if (!parsePath(Path, /*IsTypePath=*/true, Dummy) || !consume(')'))
        return false;
      Out.Left = std::move(Path);
      Out.Right.clear();
      Out.SuffixQual = false;
      return checkSplitSize(Out);
    }

    // 9. Documented §5.2 `@`-compound types (all registered on completion).
    if (peek() == '@')
      return parseAtType(Out);

    // 10. Primitive types (§5.2): never registered.
    if (isLowerAlpha(peek())) {
      std::string_view Word;
      if (!parseWord(Word))
        return false;
      std::string_view Prim = mapPrimitiveType(Word);
      if (Prim.empty())
        return false;
      Out.Left.assign(Prim);
      Out.Right.clear();
      Out.SuffixQual = false;
      return checkSplitSize(Out);
    }

    return false;
  }

  /// Parses the closed §5.2 `@`-compound types (all registered on completion).
  bool parseAtType(SplitType &Out) {
    if (consume("@cauto(")) {
      std::string Concept;
      PathInfo Dummy;
      if (!parsePath(Concept, /*IsTypePath=*/false, Dummy) || !consume(')'))
        return false;
      Out = {Concept + " auto", {}, false};
      return addSubst(Out);
    }
    if (consume("@cdauto(")) {
      std::string Concept;
      PathInfo Dummy;
      if (!parsePath(Concept, /*IsTypePath=*/false, Dummy) || !consume(')'))
        return false;
      Out = {Concept + " decltype(auto)", {}, false};
      return addSubst(Out);
    }
    if (consume("@ctad(")) {
      std::string Tpl;
      PathInfo Dummy;
      if (!parsePath(Tpl, /*IsTypePath=*/false, Dummy) || !consume(')'))
        return false;
      Out = {std::move(Tpl), {}, false};
      return addSubst(Out);
    }
    if (consume("@tp(")) {
      std::string D, I;
      if (!parseUnsignedStr(D) || !consume(',') || !parseUnsignedStr(I) ||
          !consume(')'))
        return false;
      Out = {"T" + D + "_" + I, {}, false};
      return addSubst(Out);
    }
    if (consume("@decltype(")) {
      std::string Ex;
      if (!parseExpr(Ex) || !consume(')'))
        return false;
      Out = {"decltype(" + Ex + ")", {}, false};
      return addSubst(Out);
    }
    if (consume("@vec(")) {
      std::string N, Elem;
      if (!parseUnsignedStr(N) || !consume(',') || !parseTypeStr(Elem) ||
          !consume(')'))
        return false;
      Out = {Elem + " vector[" + N + "]", {}, false};
      return addSubst(Out);
    }
    if (consume("@bitint(")) {
      bool Unsigned = consume("u,");
      if (!Unsigned && !consume("s,"))
        return false;
      std::string Bits;
      if (!parseUnsignedStr(Bits) || !consume(')'))
        return false;
      Out = {(Unsigned ? "unsigned _BitInt(" : "_BitInt(") + Bits + ")", {},
             false};
      return addSubst(Out);
    }
    if (consume("@atomic(")) {
      std::string Elem;
      if (!parseTypeStr(Elem) || !consume(')'))
        return false;
      Out = {"_Atomic(" + Elem + ")", {}, false};
      return addSubst(Out);
    }
    if (consume("@complex(")) {
      std::string Elem;
      if (!parseTypeStr(Elem) || !consume(')'))
        return false;
      Out = {Elem + " _Complex", {}, false};
      return addSubst(Out);
    }
    if (consume("@pexp(")) {
      if (!parseType(Out) || !consume(')'))
        return false;
      Out.Right += "...";
      return addSubst(Out);
    }
    if (consume("@packidx(")) {
      std::string Pat, Idx;
      if (!parseTypeStr(Pat) || !consume(',') || !parseExpr(Idx) ||
          !consume(')'))
        return false;
      Out = {Pat + "...[" + Idx + "]", {}, false};
      return addSubst(Out);
    }
    return false;
  }

  bool parseTypeStr(std::string &Out) {
    SplitType T;
    if (!parseType(T))
      return false;
    if (Out.size() + T.Left.size() + T.Right.size() > MaxOutputSize)
      return false;
    Out += T.Left;
    Out += T.Right;
    return checkSize(Out);
  }

  //===--------------------------------------------------------------------===//
  // Paths (`decl_path` and `type_path`) & entities (§5.1, §5.3)
  //===--------------------------------------------------------------------===//

  bool parseModuleName(std::string &Out) {
    bool First = true;
    while (true) {
      if (!First)
        Out.push_back('.');
      First = false;
      if (!parseIdent(Out))
        return false;
      if (!consume('.'))
        break;
    }
    return checkSize(Out);
  }

  /// Parses `decl_path` (`IsTypePath == false`) or `type_path`
  /// (`IsTypePath == true`), registering scope prefixes and template
  /// specializations in exact lockstep with `NocturneMangle.cpp` (§5.3).
  bool parsePath(std::string &Out, bool IsTypePath, PathInfo &Info) {
    DepthGuard DG(Depth);
    if (!DG.Ok || eof())
      return false;

    Info = PathInfo{};
    std::string LastBaseName;
    bool First = true;

    while (true) {
      if (First && peek() == '#') {
        SplitType Back;
        if (!parseBackref(Back))
          return false;
        Out = Back.flatten();
        LastBaseName = extractUnqualifiedBaseName(Out);
        if (!checkSize(Out))
          return false;

        if (peek() == '<') {
          bool WillRegister = IsTypePath || isTemplateFollowedByDot(Pos);
          std::string Args;
          if (!parseTemplateArgs(Args))
            return false;
          Out += Args;
          if (WillRegister && !addSubst(Out))
            return false;
        }
      } else {
        std::string SegText;
        std::string SegBaseName;
        bool IsCtor = false;
        bool IsDtor = false;
        bool AllowTplArgs = false;

        if (isPosDigit(peek())) {
          if (!parseIdent(SegText))
            return false;
          SegBaseName = SegText;
          AllowTplArgs = true;
        } else if (peek() == '@') {
          if (consume("@anon")) {
            if (consume(':')) {
              std::string Hex;
              if (!parseHexU64(Hex))
                return false;
              SegText = "(anonymous namespace #" + Hex + ")";
            } else {
              SegText = "(anonymous namespace)";
            }
          } else if (consume("@disc(")) {
            std::string Num;
            if (!parseUnsignedStr(Num) || !consume(')'))
              return false;
            SegText = "(local #" + Num + ")";
          } else if (consume("@mod(")) {
            std::string Mod;
            if (!parseModuleName(Mod) || !consume(')'))
              return false;
            SegText = "[module " + Mod + "]";
          } else if (consume("@loc(")) {
            if (!parseEntity(SegText) || !consume(')'))
              return false;
          } else if (consume("@lam(")) {
            std::string Num, TReq, Sig;
            bool HasTReq = false;
            bool HasRet = false;
            SplitType Ret;
            if (!parseUnsignedStr(Num) || !consume(','))
              return false;
            if (consume("@treq(")) {
              HasTReq = true;
              if (!parseExpr(TReq) || !consume("),"))
                return false;
            }
            if (!parseSig(Sig, HasRet, Ret) || !consume(')'))
              return false;
            SegText = "{lambda" + Sig;
            if (HasTReq)
              SegText += " requires " + TReq;
            SegText += "#" + Num + "}";
          } else if (consume("@unnamed(")) {
            std::string Num;
            if (!parseUnsignedStr(Num) || !consume(')'))
              return false;
            SegText = "(unnamed #" + Num + ")";
          } else if (consume("@sb(")) {
            std::string Num;
            if (!parseUnsignedStr(Num) || !consume(','))
              return false;
            SegText = "[";
            if (!parseIdent(SegText))
              return false;
            while (consume(',')) {
              SegText += ", ";
              if (!parseIdent(SegText))
                return false;
            }
            if (!consume(')'))
              return false;
            SegText.push_back(']');
            if (Num != "0")
              SegText += "#" + Num;
          } else if (consume("@ctor")) {
            SegText = LastBaseName.empty() ? "<ctor>" : LastBaseName;
            IsCtor = true;
            AllowTplArgs = true;
          } else if (consume("@dtor")) {
            SegText = LastBaseName.empty() ? "~<dtor>" : ("~" + LastBaseName);
            IsDtor = true;
            AllowTplArgs = true;
          } else if (consume("@conv<")) {
            std::string ConvTy;
            if (!parseTypeStr(ConvTy) || !consume('>'))
              return false;
            SegText = "operator " + ConvTy;
            AllowTplArgs = true;
          } else if (consume("@lit:")) {
            std::string Lit;
            if (!parseIdent(Lit))
              return false;
            SegText = "operator\"\"" + Lit;
            AllowTplArgs = true;
          } else if (consume("@guide")) {
            SegText = "<deduction guide>";
            AllowTplArgs = true;
          } else if (consume("@op:")) {
            std::string_view OpWord;
            if (!parseWord(OpWord))
              return false;
            std::string_view Op = mapOperator(OpWord);
            if (Op.empty())
              return false;
            SegText.assign(Op);
            AllowTplArgs = true;
          } else if (First && consume("@tp(")) {
            std::string D, I;
            if (!parseUnsignedStr(D) || !consume(',') || !parseUnsignedStr(I) ||
                !consume(')'))
              return false;
            SegText = "T" + D + "_" + I;
          } else if (First && consume("@ttp(")) {
            std::string D, I;
            if (!parseUnsignedStr(D) || !consume(',') || !parseUnsignedStr(I) ||
                !consume(')'))
              return false;
            SegText = "TT" + D + "_" + I;
            AllowTplArgs = true;
          } else if (First && consume("@decltype(")) {
            std::string Ex;
            if (!parseExpr(Ex) || !consume(')'))
              return false;
            SegText = "decltype(" + Ex + ")";
          } else {
            return false;
          }
          SegBaseName = SegText;
        } else {
          return false;
        }

        if (!First)
          Out += "::";
        Out += SegText;
        if (!checkSize(Out))
          return false;

        Info.EndsWithCtor = IsCtor;
        Info.EndsWithDtor = IsDtor;
        LastBaseName = SegBaseName;

        if (AllowTplArgs && peek() == '<') {
          bool WillRegister = IsTypePath || isTemplateFollowedByDot(Pos);
          // §5.3: register template name first, then `<args>` specialization.
          if (WillRegister && !addSubst(Out))
            return false;
          std::string Args;
          if (!parseTemplateArgs(Args))
            return false;
          Out += Args;
          if (WillRegister && !addSubst(Out))
            return false;
        } else {
          bool WillRegister = IsTypePath || isPathSegDotAt(Pos);
          if (WillRegister && !addSubst(Out))
            return false;
        }
      }

      First = false;
      if (isPathSegDotAt(Pos)) {
        ++Pos;
        continue;
      }
      break;
    }

    return checkSize(Out);
  }

  /// Parses `entity := decl_path [ treq ] [ sig ] [ req ]` (`@dtor` has no
  /// `sig`).
  bool parseEntity(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;

    std::string Path;
    PathInfo Info;
    if (!parsePath(Path, /*IsTypePath=*/false, Info))
      return false;

    std::string TReq;
    bool HasTReq = false;
    if (consume("@treq(")) {
      HasTReq = true;
      if (!parseExpr(TReq) || !consume(')'))
        return false;
    }

    if (Info.EndsWithDtor) {
      // Unified destructor has no `<sig>` in mangled form (§1.2, §5.1), but
      // C++20 destructors may carry a trailing `requires` clause (`@req(...)`).
      Out += Path + "()";
    } else if (peek() == '(') {
      std::string Sig;
      bool HasRet = false;
      SplitType Ret;
      if (!parseSig(Sig, HasRet, Ret))
        return false;
      if (HasRet) {
        Out += Ret.Left;
        if (!Ret.Left.empty() && Ret.Left.back() != ' ' &&
            Ret.Left.back() != '*' && Ret.Left.back() != '&')
          Out.push_back(' ');
        Out += Path + Sig + Ret.Right;
      } else {
        Out += Path + Sig;
      }
    } else {
      Out += Path;
    }

    std::string Req;
    bool HasReq = false;
    if (consume("@req(")) {
      HasReq = true;
      if (!parseExpr(Req) || !consume(')'))
        return false;
    }

    if (HasTReq && HasReq)
      Out += " requires (" + TReq + ") && (" + Req + ")";
    else if (HasTReq)
      Out += " requires " + TReq;
    else if (HasReq)
      Out += " requires " + Req;

    return checkSize(Out);
  }

  bool parseAdj(ThunkAdj &Adj) {
    Adj = ThunkAdj{};
    if (!parseSignedStr(Adj.NonVirtual))
      return false;
    if (consume("@v")) {
      Adj.HasVirtual = true;
      if (!parseSignedStr(Adj.Virtual))
        return false;
    }
    return true;
  }

  static std::string formatAdj(const ThunkAdj &Adj, std::string_view VTag) {
    std::string S = Adj.NonVirtual;
    if (Adj.HasVirtual) {
      S += ", ";
      S.append(VTag);
      S.push_back(' ');
      S += Adj.Virtual;
    }
    return S;
  }

public:
  explicit NocturneDemangler(std::string_view S) : Input(S) {}

  bool demangle(std::string &Out) {
    if (!consume("N!") || eof())
      return false;

    // Dispatch §5.1 top-level prefixes (all start with lowercase ASCII letters;
    // `entity` starts with a digit `1..9`, `@`, or `#`, so LL(1) disjoint).
    if (consume("vt:")) {
      std::string TypePath;
      PathInfo Dummy;
      if (!parsePath(TypePath, /*IsTypePath=*/true, Dummy) || !eof())
        return false;
      Out = "vtable for " + TypePath;
      return checkSize(Out);
    }

    if (consume("vc:")) {
      std::string Derived, Offset, Base;
      PathInfo Dummy;
      if (!parsePath(Derived, /*IsTypePath=*/true, Dummy) || !consume('@') ||
          !parseSignedStr(Offset) || !consume(':') ||
          !parsePath(Base, /*IsTypePath=*/true, Dummy) || !eof())
        return false;
      Out = "construction vtable for " + Base + "-in-" + Derived + " (offset " +
            Offset + ")";
      return checkSize(Out);
    }

    if (consume("subvt:")) {
      std::string TypePath;
      PathInfo Dummy;
      if (!parsePath(TypePath, /*IsTypePath=*/true, Dummy) || !eof())
        return false;
      Out = "sub-vtable array for " + TypePath;
      return checkSize(Out);
    }

    if (consume("ti:")) {
      std::string TypeStr;
      if (!parseTypeStr(TypeStr) || !eof())
        return false;
      Out = "typeinfo for " + TypeStr;
      return checkSize(Out);
    }

    if (consume("tb:")) {
      std::string TypePath;
      PathInfo Dummy;
      if (!parsePath(TypePath, /*IsTypePath=*/true, Dummy) || !eof())
        return false;
      Out = "typeinfo base array for " + TypePath;
      return checkSize(Out);
    }

    if (consume("ts:")) {
      std::string TypeStr;
      if (!parseTypeStr(TypeStr) || !eof())
        return false;
      Out = "typeinfo name for " + TypeStr;
      return checkSize(Out);
    }

    if (consume("gate:")) {
      std::string Path;
      PathInfo Dummy;
      if (!parsePath(Path, /*IsTypePath=*/false, Dummy) || !eof())
        return false;
      Out = "guard gate for " + Path;
      return checkSize(Out);
    }

    if (consume("init:")) {
      std::string Path;
      PathInfo Dummy;
      if (!parsePath(Path, /*IsTypePath=*/false, Dummy) || !eof())
        return false;
      Out = "dynamic initializer for " + Path;
      return checkSize(Out);
    }

    if (consume("fini:")) {
      std::string Path;
      PathInfo Dummy;
      if (!parsePath(Path, /*IsTypePath=*/false, Dummy) || !eof())
        return false;
      Out = "dynamic destructor stub for " + Path;
      return checkSize(Out);
    }

    if (consume("tmp:")) {
      std::string Num, Path;
      PathInfo Dummy;
      if (!parseUnsignedStr(Num) || !consume(':') ||
          !parsePath(Path, /*IsTypePath=*/false, Dummy) || !eof())
        return false;
      Out = "reference temporary #" + Num + " for " + Path;
      return checkSize(Out);
    }

    if (consume("tls_init:")) {
      std::string Path;
      PathInfo Dummy;
      if (!parsePath(Path, /*IsTypePath=*/false, Dummy) || !eof())
        return false;
      Out = "TLS init function for " + Path;
      return checkSize(Out);
    }

    if (consume("tls_get:")) {
      std::string Path;
      PathInfo Dummy;
      if (!parsePath(Path, /*IsTypePath=*/false, Dummy) || !eof())
        return false;
      Out = "TLS wrapper function for " + Path;
      return checkSize(Out);
    }

    if (consume("thunk:")) {
      ThunkAdj ThisAdj, RetAdj;
      bool HasRetAdj = false;
      if (!parseAdj(ThisAdj))
        return false;
      if (consume("->")) {
        HasRetAdj = true;
        if (!parseAdj(RetAdj))
          return false;
      }
      if (!consume(':'))
        return false;
      std::string Target;
      if (!parseEntity(Target) || !eof())
        return false;

      if (HasRetAdj) {
        Out = "covariant return thunk [this: " + formatAdj(ThisAdj, "vcall") +
              "; return: " + formatAdj(RetAdj, "vbase") + "] to " + Target;
      } else if (ThisAdj.HasVirtual) {
        Out = "virtual thunk [" + formatAdj(ThisAdj, "vcall") + "] to " +
              Target;
      } else {
        Out = "non-virtual thunk [" + ThisAdj.NonVirtual + "] to " + Target;
      }
      return checkSize(Out);
    }

    if (consume("mod:")) {
      std::string Mod;
      if (!parseModuleName(Mod) || !eof())
        return false;
      Out = "module initializer for " + Mod;
      return checkSize(Out);
    }

    if (consume("tpo:")) {
      SplitType Ty;
      if (!parseType(Ty) || !consume(','))
        return false;
      std::string Val;
      if (!parseValueLit(Val) || !eof())
        return false;
      Out = "template parameter object for " + Ty.flatten() + "{" + Val + "}";
      return checkSize(Out);
    }

    // Default: regular entity (function, method, constructor, destructor, var).
    if (!parseEntity(Out) || !eof())
      return false;
    return checkSize(Out);
  }
};

} // end anonymous namespace

char *llvm::nocturneDemangle(std::string_view MangledName) {
  if (MangledName.size() < 3 || MangledName[0] != 'N' || MangledName[1] != '!')
    return nullptr;

  NocturneDemangler D(MangledName);
  std::string Result;
  if (!D.demangle(Result))
    return nullptr;

  char *Buf = static_cast<char *>(std::malloc(Result.size() + 1));
  if (!Buf)
    return nullptr;
  std::memcpy(Buf, Result.data(), Result.size());
  Buf[Result.size()] = '\0';
  return Buf;
}
