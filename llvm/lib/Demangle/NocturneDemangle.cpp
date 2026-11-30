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

  bool startsWith(std::string_view Prefix) const {
    return Input.size() - Pos >= Prefix.size() &&
           Input.substr(Pos, Prefix.size()) == Prefix;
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
    // Walk backward ignoring balanced `<...>` and `(...)` to find the last `::`.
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

    // Strip trailing `<...>` template arguments if present.
    size_t LT = Tail.find('<');
    if (LT != std::string_view::npos)
      Tail = Tail.substr(0, LT);
    return std::string(Tail);
  }

  /// Scans past a balanced `<tpl_args>` starting at `LT_Pos` (`Input[LT_Pos] ==
  /// '<'`), skipping length-prefixed `ident` bytes verbatim and `->` arrows,
  /// and returns true iff the matching `>` is immediately followed by `.`.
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
      if (isPosDigit(C)) {
        char Prev = (P > 0) ? Input[P - 1] : '\0';
        bool AtIdentStart = (Prev == '.' || Prev == '(' || Prev == ',' ||
                             Prev == '<' || Prev == ':' || Prev == '{' ||
                             Prev == '&');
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
          return P < Input.size() && Input[P] == '.';
        continue;
      }
      ++P;
    }
    return false;
  }

  //===--------------------------------------------------------------------===//
  // §5.2 Primitive types and all 49 operator names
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
    if (S == "null_t") return "nullptr_t";
    if (S == "auto_t") return "auto";
    if (S == "dauto_t") return "decltype(auto)";
    if (S == "half")   return "__fp16";
    if (S == "f128")   return "__float128";
    if (S == "ibm128") return "__ibm128";
    if (S == "dep_t")  return "<dependent>";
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
    if (!ValStr.empty() && (ValStr[0] == '&' || ValStr[0] == '{'))
      return ValStr;
    return "(" + TypeStr + ")" + ValStr;
  }

  //===--------------------------------------------------------------------===//
  // Expressions & value literals (inside `@val` / `@decltype` / `[?expr]`)
  //===--------------------------------------------------------------------===//

  bool parseExpr(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok || eof())
      return false;

    if (startsWith("@e(")) {
      Pos += 3;
      std::string Kind;
      while (!eof() && isWordChar(peek()))
        Kind.push_back(Input[Pos++]);
      if (Kind.empty())
        return false;

      if (Kind == "null") {
        if (!consume(')'))
          return false;
        Out += "nullptr";
        return checkSize(Out);
      }
      if (Kind == "nttp") {
        if (!consume(','))
          return false;
        std::string D, I;
        if (!parseUnsignedStr(D) || !consume(',') || !parseUnsignedStr(I) ||
            !consume(')'))
          return false;
        Out += "V" + D + "_" + I;
        return checkSize(Out);
      }
      if (Kind == "ref") {
        if (!consume(','))
          return false;
        std::string Ref;
        if (!parseEntity(Ref) || !consume(')'))
          return false;
        Out += Ref;
        return checkSize(Out);
      }
      if (Kind == "uop") {
        std::string Op, Sub;
        if (!consume(',') || !parseUnsignedStr(Op) || !consume(',') ||
            !parseExpr(Sub) || !consume(')'))
          return false;
        Out += "uop#" + Op + "(" + Sub + ")";
        return checkSize(Out);
      }
      if (Kind == "bop") {
        std::string Op, LHS, RHS;
        if (!consume(',') || !parseUnsignedStr(Op) || !consume(',') ||
            !parseExpr(LHS) || !consume(',') || !parseExpr(RHS) ||
            !consume(')'))
          return false;
        Out += "(" + LHS + " bop#" + Op + " " + RHS + ")";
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
      if (Kind == "cast") {
        std::string Ty, Sub;
        if (!consume(',') || !parseTypeStr(Ty) || !consume(',') ||
            !parseExpr(Sub) || !consume(')'))
          return false;
        Out += "(" + Ty + ")" + Sub;
        return checkSize(Out);
      }
      if (Kind == "trait") {
        std::string TK, Arg;
        if (!consume(',') || !parseUnsignedStr(TK) || !consume(','))
          return false;
        if (consume("ty,")) {
          if (!parseTypeStr(Arg))
            return false;
        } else if (consume("ex,")) {
          if (!parseExpr(Arg))
            return false;
        } else {
          return false;
        }
        if (!consume(')'))
          return false;
        Out += "trait#" + TK + "(" + Arg + ")";
        return checkSize(Out);
      }
      if (Kind == "packlen") {
        if (!consume(','))
          return false;
        std::string Pack;
        size_t SavePos = Pos;
        if (!isPosDigit(peek()) || !parseIdent(Pack)) {
          // Depth,index (or fallback 0) rather than length-prefixed ident.
          Pos = SavePos;
          Pack.clear();
          std::string A;
          if (!parseUnsignedStr(A))
            return false;
          if (consume(',')) {
            std::string B;
            if (!parseUnsignedStr(B))
              return false;
            Pack = "P" + A + "_" + B;
          } else {
            Pack = A;
          }
        }
        if (!consume(')'))
          return false;
        Out += "sizeof...(" + Pack + ")";
        return checkSize(Out);
      }
      if (Kind == "mem" || Kind == "dmem") {
        std::string Base, Mem;
        if (!consume(',') || !parseExpr(Base) || !consume(','))
          return false;
        if (!parseExprMemberName(Mem) || !consume(')'))
          return false;
        Out += Base + "." + Mem;
        return checkSize(Out);
      }
      if (Kind == "dref") {
        std::string Qual, Name;
        if (!consume(',') || !parseTypeStr(Qual) || !consume(',') ||
            !parseExprMemberName(Name) || !consume(')'))
          return false;
        Out += Qual + "::" + Name;
        return checkSize(Out);
      }
      if (Kind == "ulookup") {
        std::string Name;
        if (!consume(',') || !parseExprMemberName(Name) || !consume(')'))
          return false;
        Out += Name;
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
        std::string Op, LHS, RHS;
        if (!consume(',') || !parseUnsignedStr(Op) || !consume(',') ||
            !parseExpr(LHS) || !consume(',') || !parseExpr(RHS) ||
            !consume(')'))
          return false;
        Out += "(" + LHS + " fold#" + Op + " " + RHS + ")";
        return checkSize(Out);
      }
      if (Kind == "typeid") {
        std::string Arg;
        if (!consume(','))
          return false;
        if (consume("ty,")) {
          if (!parseTypeStr(Arg))
            return false;
        } else if (consume("ex,")) {
          if (!parseExpr(Arg))
            return false;
        } else {
          return false;
        }
        if (!consume(')'))
          return false;
        Out += "typeid(" + Arg + ")";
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
      if (Kind == "k") {
        std::string StmtK, Ty;
        if (!consume(',') || !parseUnsignedStr(StmtK) || !consume(',') ||
            !parseTypeStr(Ty) || !consume(')'))
          return false;
        Out += "<expr#" + StmtK + ":" + Ty + ">";
        return checkSize(Out);
      }
      return false;
    }

    return parseValueLit(Out);
  }

  bool parseExprMemberName(std::string &Out) {
    if (isPosDigit(peek()))
      return parseIdent(Out);
    if (startsWith("@op:")) {
      Pos += 4;
      size_t Start = Pos;
      while (!eof() && isWordChar(peek()))
        ++Pos;
      std::string_view Mapped = mapOperator(Input.substr(Start, Pos - Start));
      if (Mapped.empty())
        return false;
      Out.append(Mapped);
      return checkSize(Out);
    }
    if (consume("@ctor")) {
      Out += "<ctor>";
      return true;
    }
    if (consume("@dtor")) {
      Out += "<dtor>";
      return true;
    }
    if (startsWith("@conv<")) {
      Pos += 6;
      std::string Ty;
      if (!parseTypeStr(Ty) || !consume('>'))
        return false;
      Out += "operator " + Ty;
      return checkSize(Out);
    }
    if (startsWith("@lit:")) {
      Pos += 5;
      std::string Id;
      if (!parseIdent(Id))
        return false;
      Out += "operator\"\"" + Id;
      return checkSize(Out);
    }
    if (consume('0')) {
      Out.push_back('0');
      return true;
    }
    return false;
  }

  bool parseValueLit(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok || eof())
      return false;

    if (startsWith("@e("))
      return parseExpr(Out);
    if (consume("null")) {
      Out += "null";
      return checkSize(Out);
    }
    if (consume("true")) {
      Out += "true";
      return checkSize(Out);
    }
    if (consume("false")) {
      Out += "false";
      return checkSize(Out);
    }
    if (consume("undef")) {
      Out += "<undef>";
      return checkSize(Out);
    }
    if (consume('&')) {
      Out.push_back('&');
      if (consume("null")) {
        Out += "null";
      } else if (startsWith("@e(")) {
        if (!parseExpr(Out))
          return false;
      } else {
        if (!parseEntity(Out))
          return false;
      }
      if (consume('+')) {
        Out += " + ";
        if (!parseSignedStr(Out))
          return false;
      }
      return checkSize(Out);
    }
    if (consume('{')) {
      Out.push_back('{');
      bool First = true;
      while (!eof() && peek() != '}') {
        if (!First) {
          if (!consume(','))
            return false;
          Out += ", ";
        }
        First = false;
        if (consume("...")) {
          Out += "...";
          if (!parseValueLit(Out))
            return false;
          continue;
        }
        // Check union initializer `<ident>=<val>` or `<uint>=<val>`.
        size_t SavePos = Pos;
        std::string Field;
        if (isPosDigit(peek()) && parseIdent(Field) && consume('=')) {
          Out += "." + Field + " = ";
          if (!parseValueLit(Out))
            return false;
          continue;
        }
        Pos = SavePos;
        Field.clear();
        if (isDigit(peek()) && parseUnsignedStr(Field) && consume('=')) {
          Out += ".#" + Field + " = ";
          if (!parseValueLit(Out))
            return false;
          continue;
        }
        Pos = SavePos;
        if (!parseValueLit(Out))
          return false;
      }
      if (!consume('}'))
        return false;
      Out.push_back('}');
      return checkSize(Out);
    }
    if (startsWith("0x") || startsWith("0X")) {
      size_t Start = Pos;
      Pos += 2;
      size_t HexStart = Pos;
      while (!eof() && isHexDigit(peek()))
        ++Pos;
      if (Pos == HexStart)
        return false;
      Out.append(Input.substr(Start, Pos - Start));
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
      if (!parsePath(Out, /*IsTypePath=*/false, Dummy))
        return false;
      if (!consume(')'))
        return false;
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

    // Parse parameters first; note `t` (explicit-this) appears after `)`.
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

    // 5. Arrays: `[N]T`, `[]T`, `[?]T`, `[?expr]T`.
    if (consume('[')) {
      std::string SizeStr;
      if (consume(']')) {
        // Unbounded array T[].
      } else if (consume('?')) {
        if (!consume(']')) {
          if (!parseExpr(SizeStr) || !consume(']'))
            return false;
        }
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

    // 8. Class / enum / tag type: `t(type_path)`.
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

    // 9. Extended `@...(...)` compound types (all registered on completion).
    if (peek() == '@')
      return parseExtendedType(Out);

    // 10. Primitive types (§5.2): never registered.
    if (isLowerAlpha(peek())) {
      size_t Start = Pos;
      while (!eof() && isWordChar(peek()))
        ++Pos;
      std::string_view Word = Input.substr(Start, Pos - Start);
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

  bool parseExtendedType(SplitType &Out) {
    if (consume("@as(")) {
      std::string AS;
      if (!parseUnsignedStr(AS) || !consume(',') || !parseType(Out) ||
          !consume(')'))
        return false;
      applySingleQual(Out, "__attribute__((address_space(" + AS + ")))");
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
    if (consume("@dvec(")) {
      std::string N, Elem;
      if (!parseExpr(N) || !consume(',') || !parseTypeStr(Elem) ||
          !consume(')'))
        return false;
      Out = {Elem + " vector[" + N + "]", {}, false};
      return addSubst(Out);
    }
    if (consume("@mat(")) {
      std::string R, C, Elem;
      if (!parseUnsignedStr(R) || !consume(',') || !parseUnsignedStr(C) ||
          !consume(',') || !parseTypeStr(Elem) || !consume(')'))
        return false;
      Out = {Elem + " matrix[" + R + "][" + C + "]", {}, false};
      return addSubst(Out);
    }
    if (consume("@dmat(")) {
      std::string R, C, Elem;
      if (!parseExpr(R) || !consume(',') || !parseExpr(C) || !consume(',') ||
          !parseTypeStr(Elem) || !consume(')'))
        return false;
      Out = {Elem + " matrix[" + R + "][" + C + "]", {}, false};
      return addSubst(Out);
    }
    if (consume("@cplx(")) {
      std::string Elem;
      if (!parseTypeStr(Elem) || !consume(')'))
        return false;
      Out = {Elem + " _Complex", {}, false};
      return addSubst(Out);
    }
    if (consume("@atom(")) {
      std::string Elem;
      if (!parseTypeStr(Elem) || !consume(')'))
        return false;
      Out = {"_Atomic(" + Elem + ")", {}, false};
      return addSubst(Out);
    }
    if (consume("@bi(") || consume("@bu(")) {
      bool Unsigned = (Input[Pos - 2] == 'u');
      std::string Bits;
      if (!parseUnsignedStr(Bits) || !consume(')'))
        return false;
      Out = {(Unsigned ? "unsigned _BitInt(" : "_BitInt(") + Bits + ")", {},
             false};
      return addSubst(Out);
    }
    if (consume("@dbi(") || consume("@dbu(")) {
      bool Unsigned = (Input[Pos - 2] == 'u');
      std::string Bits;
      if (!parseExpr(Bits) || !consume(')'))
        return false;
      Out = {(Unsigned ? "unsigned _BitInt(" : "_BitInt(") + Bits + ")", {},
             false};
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
    if (consume("@tpack(")) {
      std::string I;
      if (!parseUnsignedStr(I) || !consume(')'))
        return false;
      Out = {"TPack#" + I, {}, false};
      return addSubst(Out);
    }
    if (consume("@btpack(")) {
      std::string Arg;
      if (!parseTemplateArg(Arg) || !consume(')'))
        return false;
      Out = {Arg, {}, false};
      return addSubst(Out);
    }
    if (consume("@pexp(")) {
      if (!parseType(Out) || !consume(')'))
        return false;
      Out.Right += "...";
      return addSubst(Out);
    }
    if (consume("@pidx(")) {
      std::string Pat, Idx;
      if (!parseTypeStr(Pat) || !consume(',') || !parseExpr(Idx) ||
          !consume(')'))
        return false;
      Out = {Pat + "...[" + Idx + "]", {}, false};
      return addSubst(Out);
    }
    if (consume("@decltype(")) {
      std::string Ex;
      if (!parseExpr(Ex) || !consume(')'))
        return false;
      Out = {"decltype(" + Ex + ")", {}, false};
      return addSubst(Out);
    }
    if (consume("@dep(")) {
      std::string Qual, Name;
      if (!parseTypeStr(Qual) || !consume(',') || !parseExprMemberName(Name) ||
          !consume(')'))
        return false;
      Out = {"typename " + Qual + "::" + Name, {}, false};
      return addSubst(Out);
    }
    if (consume("@tpltype(")) {
      std::string Name;
      PathInfo Dummy;
      if (!parsePath(Name, /*IsTypePath=*/false, Dummy) || !consume(')'))
        return false;
      Out = {Name, {}, false};
      return addSubst(Out);
    }
    if (consume("@cauto(")) {
      std::string Concept;
      PathInfo Dummy;
      if (!parsePath(Concept, /*IsTypePath=*/false, Dummy) || !consume(')'))
        return false;
      Out = {Concept + " auto", {}, false};
      return addSubst(Out);
    }
    if (consume("@dtpl(")) {
      std::string Name;
      PathInfo Dummy;
      if (!parsePath(Name, /*IsTypePath=*/false, Dummy) || !consume(')'))
        return false;
      Out = {Name, {}, false};
      return addSubst(Out);
    }
    if (consume("@blk(")) {
      if (!parseType(Out) || !consume(')'))
        return false;
      applyDeclaratorOp(Out, "^");
      return addSubst(Out);
    }
    if (consume("@das(")) {
      std::string AS;
      if (!parseExpr(AS) || !consume(',') || !parseType(Out) || !consume(')'))
        return false;
      applySingleQual(Out, "__attribute__((address_space(" + AS + ")))");
      return addSubst(Out);
    }
    if (consume("@utx(")) {
      std::string K, Base;
      if (!parseUnsignedStr(K) || !consume(',') || !parseTypeStr(Base) ||
          !consume(')'))
        return false;
      Out = {"__utx#" + K + "(" + Base + ")", {}, false};
      return addSubst(Out);
    }
    if (consume("@using(")) {
      std::string P;
      PathInfo Dummy;
      if (!parsePath(P, /*IsTypePath=*/false, Dummy) || !consume(')'))
        return false;
      Out = {P, {}, false};
      return addSubst(Out);
    }
    if (consume("@pipe(")) {
      bool ReadOnly = consume("r,");
      if (!ReadOnly && !consume("w,"))
        return false;
      std::string Elem;
      if (!parseTypeStr(Elem) || !consume(')'))
        return false;
      Out = {(ReadOnly ? "read_only pipe " : "write_only pipe ") + Elem, {},
             false};
      return addSubst(Out);
    }
    if (consume("@ovf(")) {
      bool Wrap = consume("w,");
      if (!Wrap && !consume("t,"))
        return false;
      std::string Elem;
      if (!parseTypeStr(Elem) || !consume(')'))
        return false;
      Out = {(Wrap ? "__ob_wrap " : "__ob_trap ") + Elem, {}, false};
      return addSubst(Out);
    }
    if (consume("@objc(")) {
      std::string Name;
      if (!parseIdent(Name) || !consume(')'))
        return false;
      Out = {Name, {}, false};
      return addSubst(Out);
    }
    if (consume("@objcobj(")) {
      if (!parseType(Out) || !consume(')'))
        return false;
      return addSubst(Out);
    }
    if (consume("@raw(")) {
      std::string K;
      if (!parseUnsignedStr(K) || !consume(')'))
        return false;
      Out = {"<type#" + K + ">", {}, false};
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

  bool parseOptionalDiscriminator(std::string &Out) {
    if (startsWith("@d")) {
      Pos += 2;
      std::string Disc;
      if (!parseUnsignedStr(Disc))
        return false;
      // Local discriminator disambiguates static locals/types without clutter.
      (void)Disc;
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
          if (!parseOptionalDiscriminator(Out))
            return false;
          if (WillRegister && !addSubst(Out))
            return false;
        }
      } else {
        std::string SegText;
        std::string SegBaseName;
        bool IsCtor = false;
        bool IsDtor = false;

        if (isPosDigit(peek())) {
          if (!parseIdent(SegText))
            return false;
          SegBaseName = SegText;
        } else if (peek() == '@') {
          if (consume("@anon")) {
            if (consume(':')) {
              size_t HexStart = Pos;
              while (!eof() && isHexDigit(peek()))
                ++Pos;
              if (Pos == HexStart)
                return false;
            }
            SegText = "(anonymous namespace)";
          } else if (consume("@loc(")) {
            if (!parseEntity(SegText) || !consume(')'))
              return false;
          } else if (consume("@lam(")) {
            std::string Num, Sig;
            bool HasRet = false;
            SplitType Ret;
            if (!parseUnsignedStr(Num) || !consume(',') ||
                !parseSig(Sig, HasRet, Ret) || !consume(')'))
              return false;
            SegText = "{lambda" + Sig + "#" + Num + "}";
          } else if (consume("@unnamed(")) {
            std::string Num;
            if (!parseUnsignedStr(Num) || !consume(')'))
              return false;
            SegText = "(unnamed #" + Num + ")";
          } else if (consume("@mod(")) {
            std::string Mod;
            if (!parseModuleName(Mod) || !consume(')'))
              return false;
            SegText = "[module " + Mod + "]";
          } else if (consume("@ctor")) {
            SegText = LastBaseName.empty() ? "<ctor>" : LastBaseName;
            IsCtor = true;
          } else if (consume("@dtor")) {
            SegText = LastBaseName.empty() ? "~<dtor>" : ("~" + LastBaseName);
            IsDtor = true;
          } else if (consume("@conv<")) {
            std::string ConvTy;
            if (!parseTypeStr(ConvTy) || !consume('>'))
              return false;
            SegText = "operator " + ConvTy;
          } else if (consume("@lit:")) {
            std::string Lit;
            if (!parseIdent(Lit))
              return false;
            SegText = "operator\"\"" + Lit;
          } else if (consume("@guide")) {
            SegText = "<deduction guide>";
          } else if (consume("@op:")) {
            size_t Start = Pos;
            while (!eof() && isWordChar(peek()))
              ++Pos;
            std::string_view Op = mapOperator(Input.substr(Start, Pos - Start));
            if (Op.empty())
              return false;
            SegText.assign(Op);
          } else if (consume("@decomp(")) {
            SegText = "[";
            bool FirstB = true;
            while (!eof() && peek() != ')') {
              if (!FirstB) {
                if (!consume(','))
                  return false;
                SegText += ", ";
              }
              FirstB = false;
              if (!parseIdent(SegText))
                return false;
            }
            if (!consume(')'))
              return false;
            SegText.push_back(']');
          } else if (consume("@tp(")) {
            std::string D, I;
            if (!parseUnsignedStr(D) || !consume(',') || !parseUnsignedStr(I) ||
                !consume(')'))
              return false;
            SegText = "T" + D + "_" + I;
          } else if (consume("@tpack(")) {
            std::string I;
            if (!parseUnsignedStr(I) || !consume(')'))
              return false;
            SegText = "TPack#" + I;
          } else if (consume("@dep(")) {
            std::string Qual, Name;
            if (!parseTypeStr(Qual) || !consume(',') ||
                !parseExprMemberName(Name) || !consume(')'))
              return false;
            SegText = Qual + "::" + Name;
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

        if (peek() == '<') {
          bool WillRegister = IsTypePath || isTemplateFollowedByDot(Pos);
          // §5.3: register template name first, then `<args>` specialization.
          if (WillRegister && !addSubst(Out))
            return false;
          std::string Args;
          if (!parseTemplateArgs(Args))
            return false;
          Out += Args;
          if (!parseOptionalDiscriminator(Out))
            return false;
          if (WillRegister && !addSubst(Out))
            return false;
        } else {
          if (!parseOptionalDiscriminator(Out))
            return false;
          bool WillRegister = IsTypePath || (peek() == '.');
          if (WillRegister && !addSubst(Out))
            return false;
        }
      }

      First = false;
      if (consume('.'))
        continue;
      break;
    }

    return checkSize(Out);
  }

  /// Parses `entity := decl_path [ sig ]` (`@dtor` has no `sig`).
  bool parseEntity(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;

    std::string Path;
    PathInfo Info;
    if (!parsePath(Path, /*IsTypePath=*/false, Info))
      return false;

    if (Info.EndsWithDtor) {
      // Unified destructor has no `<sig>` in mangled form (§1.2, §5.1).
      Out += Path + "()";
      return checkSize(Out);
    }

    if (peek() == '(') {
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
      return checkSize(Out);
    }

    Out += Path;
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

    if (consume("seh_filter:")) {
      std::string Target;
      if (!parseEntity(Target) || !eof())
        return false;
      Out = "SEH filter for " + Target;
      return checkSize(Out);
    }

    if (consume("seh_finally:")) {
      std::string Target;
      if (!parseEntity(Target) || !eof())
        return false;
      Out = "SEH finally for " + Target;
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
