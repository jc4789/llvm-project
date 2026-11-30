//===--- NocturneDemangle.cpp - Nocturne native C++ ABI demangler ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Standalone recursive-descent demangler for the Nocturne native 64-bit C++
/// ABI (`N$` word-tagged `$`-delimited encoding, see docs/nocturne-cxx-abi.md
/// §5).
///
//===----------------------------------------------------------------------===//

#include "llvm/Demangle/Demangle.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>

namespace {

struct SplitType {
  std::string Left;
  std::string Right;
  bool SuffixQual = false;
};

struct ThunkAdj {
  std::string NonVirtual;
  bool HasVirtual = false;
  std::string Virtual;
};

struct Token {
  std::string Text;
  size_t EndPos = 0;
  bool HadEscape = false;
  bool FollowedByDelim = false;

  bool isKeyword(std::string_view KW) const {
    return !HadEscape && Text == KW;
  }
};

struct PathInfo {
  bool EndsWithCtor = false;
  bool EndsWithDtor = false;
};

enum PathFlags : unsigned {
  PF_None = 0,
  PF_AllowSpecialNames = 1u << 0,
  PF_StopOnEnd = 1u << 1,
  PF_StopOnSig = 1u << 2,
  PF_StopOnAt = 1u << 3,
  PF_StopOnSub = 1u << 4,
};

class NocturneDemangler {
  static constexpr size_t MaxRecursionDepth = 256;
  static constexpr size_t MaxOutputSize = 1024 * 1024;

  std::string_view Input;
  size_t Pos = 0;
  size_t Depth = 0;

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

  static bool isHexDigit(char C) {
    return isDigit(C) || (C >= 'a' && C <= 'f') || (C >= 'A' && C <= 'F');
  }

  static bool isValidChar(unsigned char C) {
    return (C >= 0x21 && C <= 0x7e) || C >= 0x80;
  }

  static bool isUnsignedDigits(std::string_view S) {
    if (S.empty())
      return false;
    for (char C : S) {
      if (!isDigit(C))
        return false;
    }
    return true;
  }

  static bool isHexDigits(std::string_view S) {
    if (S.empty())
      return false;
    for (char C : S) {
      if (!isHexDigit(C))
        return false;
    }
    return true;
  }

  static bool parseSignedToken(const Token &Tok, std::string &Out) {
    if (Tok.HadEscape || Tok.Text.empty())
      return false;
    std::string_view S = Tok.Text;
    if (S[0] == 'n' || S[0] == '-') {
      std::string_view Mag = S.substr(1);
      if (!isUnsignedDigits(Mag))
        return false;
      Out.push_back('-');
      Out.append(Mag);
      return true;
    }
    if (!isUnsignedDigits(S))
      return false;
    Out.append(S);
    return true;
  }

  static bool isAnonNamespaceText(std::string_view S) {
    if (S == "anon")
      return true;
    if (S.size() > 5 && S.substr(0, 5) == "anon_")
      return isHexDigits(S.substr(5));
    return false;
  }

  bool eof() const { return Pos >= Input.size(); }

  bool atDelim() const { return Pos < Input.size() && Input[Pos] == '$'; }

  bool consumeDelim() {
    if (!atDelim())
      return false;
    ++Pos;
    return true;
  }

  bool checkSize(const std::string &S) const {
    return S.size() <= MaxOutputSize;
  }

  bool checkSplitSize(const SplitType &T) const {
    return T.Left.size() <= MaxOutputSize &&
           T.Right.size() <= MaxOutputSize - T.Left.size();
  }

  // Peek a single `$`-delimited token starting at StartPos, unescaping `$$` to
  // a literal `$`. Rejects empty tokens and control/whitespace characters.
  bool peekTokenAt(size_t StartPos, Token &Tok) const {
    if (StartPos >= Input.size())
      return false;
    Tok.Text.clear();
    Tok.HadEscape = false;
    Tok.FollowedByDelim = false;

    size_t P = StartPos;
    while (P < Input.size()) {
      unsigned char C = static_cast<unsigned char>(Input[P]);
      if (!isValidChar(C))
        return false;
      if (C == '$') {
        if (P + 1 < Input.size() && Input[P + 1] == '$') {
          Tok.Text.push_back('$');
          Tok.HadEscape = true;
          P += 2;
          if (Tok.Text.size() > MaxOutputSize)
            return false;
          continue;
        }
        Tok.FollowedByDelim = true;
        break;
      }
      Tok.Text.push_back(static_cast<char>(C));
      ++P;
      if (Tok.Text.size() > MaxOutputSize)
        return false;
    }

    if (Tok.Text.empty())
      return false;
    Tok.EndPos = P;
    return true;
  }

  bool readToken(Token &Tok) {
    if (!peekTokenAt(Pos, Tok))
      return false;
    Pos = Tok.EndPos;
    return true;
  }

  bool peekAfterDelim(Token &Tok) const {
    if (!atDelim())
      return false;
    return peekTokenAt(Pos + 1, Tok);
  }

  bool consumeDelimKeyword(std::string_view KW) {
    Token Tok;
    if (!peekAfterDelim(Tok) || !Tok.isKeyword(KW))
      return false;
    Pos = Tok.EndPos;
    return true;
  }

  // Map §5.2 primitive type words to their Nocturne C++ display names.
  // Per docs/nocturne-native-abi.md §0: `int` is 64-bit (`i64`/`u64`) and
  // 32-bit integers are `__int32` / `unsigned __int32` (`i32`/`u32`).
  static std::string_view mapPrimitiveType(std::string_view S) {
    if (S == "void")
      return "void";
    if (S == "bool")
      return "bool";
    if (S == "char")
      return "char";
    if (S == "s8")
      return "signed char";
    if (S == "u8")
      return "unsigned char";
    if (S == "i16")
      return "short";
    if (S == "u16")
      return "unsigned short";
    if (S == "i32")
      return "__int32";
    if (S == "u32")
      return "unsigned __int32";
    if (S == "i64")
      return "int";
    if (S == "u64")
      return "unsigned int";
    if (S == "long")
      return "long";
    if (S == "ulong")
      return "unsigned long";
    if (S == "llong")
      return "long long";
    if (S == "ullong")
      return "unsigned long long";
    if (S == "i128")
      return "__int128";
    if (S == "u128")
      return "unsigned __int128";
    if (S == "wchar")
      return "wchar_t";
    if (S == "c8")
      return "char8_t";
    if (S == "c16")
      return "char16_t";
    if (S == "c32")
      return "char32_t";
    if (S == "f16")
      return "_Float16";
    if (S == "bf16")
      return "__bf16";
    if (S == "f32")
      return "float";
    if (S == "f64")
      return "double";
    if (S == "ldbl")
      return "long double";
    if (S == "null_t")
      return "nullptr_t";
    if (S == "auto_t")
      return "auto";
    return {};
  }

  // Map all 49 §5.2 operator words (`op_*`) to C++ operator spellings.
  static std::string_view mapOperator(std::string_view S) {
    if (S.size() < 4 || S.substr(0, 3) != "op_")
      return {};
    std::string_view Op = S.substr(3);
    if (Op == "new")
      return "operator new";
    if (Op == "new_arr")
      return "operator new[]";
    if (Op == "del")
      return "operator delete";
    if (Op == "del_arr")
      return "operator delete[]";
    if (Op == "add" || Op == "pos")
      return "operator+";
    if (Op == "sub" || Op == "neg")
      return "operator-";
    if (Op == "mul" || Op == "deref")
      return "operator*";
    if (Op == "div")
      return "operator/";
    if (Op == "mod")
      return "operator%";
    if (Op == "bitand" || Op == "addr")
      return "operator&";
    if (Op == "bitor")
      return "operator|";
    if (Op == "bitxor")
      return "operator^";
    if (Op == "bitnot")
      return "operator~";
    if (Op == "not")
      return "operator!";
    if (Op == "assign")
      return "operator=";
    if (Op == "add_eq")
      return "operator+=";
    if (Op == "sub_eq")
      return "operator-=";
    if (Op == "mul_eq")
      return "operator*=";
    if (Op == "div_eq")
      return "operator/=";
    if (Op == "mod_eq")
      return "operator%=";
    if (Op == "and_eq")
      return "operator&=";
    if (Op == "or_eq")
      return "operator|=";
    if (Op == "xor_eq")
      return "operator^=";
    if (Op == "shl_eq")
      return "operator<<=";
    if (Op == "shr_eq")
      return "operator>>=";
    if (Op == "lt")
      return "operator<";
    if (Op == "gt")
      return "operator>";
    if (Op == "eq")
      return "operator==";
    if (Op == "ne")
      return "operator!=";
    if (Op == "le")
      return "operator<=";
    if (Op == "ge")
      return "operator>=";
    if (Op == "cmp")
      return "operator<=>";
    if (Op == "shl")
      return "operator<<";
    if (Op == "shr")
      return "operator>>";
    if (Op == "and")
      return "operator&&";
    if (Op == "or")
      return "operator||";
    if (Op == "inc")
      return "operator++";
    if (Op == "dec")
      return "operator--";
    if (Op == "comma")
      return "operator,";
    if (Op == "memptr")
      return "operator->*";
    if (Op == "arrow")
      return "operator->";
    if (Op == "call")
      return "operator()";
    if (Op == "index")
      return "operator[]";
    if (Op == "await")
      return "operator co_await";
    if (Op == "cond")
      return "operator?";
    return {};
  }

  static bool canStartTypeToken(const Token &Tok) {
    if (Tok.HadEscape)
      return false;
    if (!mapPrimitiveType(Tok.Text).empty())
      return true;
    const std::string &S = Tok.Text;
    return S == "ptr" || S == "ref" || S == "rref" || S == "const" ||
           S == "vol" || S == "restr" || S == "arr" || S == "mptr" ||
           S == "fn" || S == "type";
  }

  static bool canStartTemplateArgToken(const Token &Tok) {
    if (Tok.HadEscape)
      return false;
    return canStartTypeToken(Tok) || Tok.Text == "val" || Tok.Text == "pack" ||
           Tok.Text == "tmpl" || Tok.Text == "end";
  }

  static bool isMethodQualToken(const Token &Tok) {
    if (Tok.HadEscape)
      return false;
    const std::string &S = Tok.Text;
    return S == "m_const" || S == "m_vol" || S == "m_restr" || S == "m_lref" ||
           S == "m_rref" || S == "m_noexc" || S == "m_this";
  }

  static bool endsWithOpenDeclarator(const std::string &S) {
    if (S.size() >= 2 && S[S.size() - 2] == '(' &&
        (S.back() == '*' || S.back() == '&'))
      return true;
    if (S.size() >= 3 && S.compare(S.size() - 3, 3, "(&&") == 0)
      return true;
    return false;
  }

  static void applyQualifiers(SplitType &T, bool IsConst, bool IsVolatile,
                              bool IsRestrict) {
    std::string Quals;
    if (IsConst)
      Quals += "const";
    if (IsVolatile) {
      if (!Quals.empty())
        Quals.push_back(' ');
      Quals += "volatile";
    }
    if (IsRestrict) {
      if (!Quals.empty())
        Quals.push_back(' ');
      Quals += "restrict";
    }
    if (Quals.empty())
      return;

    if (T.Right.empty()) {
      if (T.SuffixQual) {
        T.Left.push_back(' ');
        T.Left += Quals;
      } else {
        T.Left = Quals + " " + T.Left;
      }
    } else if (T.Right[0] == '[') {
      if (T.SuffixQual) {
        T.Left.push_back(' ');
        T.Left += Quals;
      } else {
        T.Left = Quals + " " + T.Left;
      }
    } else if (T.Right[0] == ')') {
      T.Left.push_back(' ');
      T.Left += Quals;
    } else {
      T.Right.push_back(' ');
      T.Right += Quals;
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

  // Format a non-type template value argument: val$<T>$<num>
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
    return "(" + TypeStr + ")" + ValStr;
  }

  static bool parseTemplateValueLiteral(const Token &Tok, std::string &Out) {
    if (Tok.HadEscape || Tok.Text.empty())
      return false;
    std::string_view S = Tok.Text;
    if (S == "true" || S == "false" || S == "null" || S == "nullptr") {
      Out.append(S);
      return true;
    }
    if (S.size() > 2 && S[0] == '0' && (S[1] == 'x' || S[1] == 'X') &&
        isHexDigits(S.substr(2))) {
      Out.append(S);
      return true;
    }
    return parseSignedToken(Tok, Out);
  }

  // Parse a type into SplitType (`Left` + `Right`).
  // On entry, Pos points to the first character of the type's leading token.
  // On exit, Pos points right after the type's last token (at `$` or EOF).
  bool parseType(SplitType &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;

    Token Tok;
    if (!readToken(Tok))
      return false;
    if (Tok.HadEscape)
      return false;

    // Primitive types (§5.2)
    std::string_view Prim = mapPrimitiveType(Tok.Text);
    if (!Prim.empty()) {
      Out.Left.assign(Prim);
      Out.Right.clear();
      Out.SuffixQual = false;
      return checkSplitSize(Out);
    }

    // Stacked CVR qualifiers: const$, vol$, restr$
    if (Tok.Text == "const" || Tok.Text == "vol" || Tok.Text == "restr") {
      bool IsConst = (Tok.Text == "const");
      bool IsVol = (Tok.Text == "vol");
      bool IsRestr = (Tok.Text == "restr");

      while (true) {
        if (!consumeDelim())
          return false;
        Token Next;
        if (!peekTokenAt(Pos, Next))
          return false;
        if (Next.isKeyword("const")) {
          IsConst = true;
          Pos = Next.EndPos;
        } else if (Next.isKeyword("vol")) {
          IsVol = true;
          Pos = Next.EndPos;
        } else if (Next.isKeyword("restr")) {
          IsRestr = true;
          Pos = Next.EndPos;
        } else {
          break;
        }
      }

      if (!parseType(Out))
        return false;
      applyQualifiers(Out, IsConst, IsVol, IsRestr);
      return checkSplitSize(Out);
    }

    // Pointer / lvalue ref / rvalue ref: ptr$<T>, ref$<T>, rref$<T>
    if (Tok.Text == "ptr" || Tok.Text == "ref" || Tok.Text == "rref") {
      if (!consumeDelim())
        return false;
      if (!parseType(Out))
        return false;
      std::string_view Op =
          (Tok.Text == "ptr") ? "*" : (Tok.Text == "ref" ? "&" : "&&");
      applyDeclaratorOp(Out, Op);
      return checkSplitSize(Out);
    }

    // Array: arr$<size>$<T> or arr$u$<T>
    if (Tok.Text == "arr") {
      if (!consumeDelim())
        return false;
      Token SizeTok;
      if (!readToken(SizeTok) || SizeTok.HadEscape)
        return false;
      std::string SizeStr;
      if (SizeTok.Text == "u") {
        // Unbounded array T[].
      } else if (isUnsignedDigits(SizeTok.Text)) {
        SizeStr = SizeTok.Text;
      } else {
        return false;
      }
      if (!consumeDelim())
        return false;
      if (!parseType(Out))
        return false;
      Out.Right = "[" + SizeStr + "]" + Out.Right;
      return checkSplitSize(Out);
    }

    // Member pointer: mptr$<Record>$<Member>
    if (Tok.Text == "mptr") {
      if (!consumeDelim())
        return false;
      std::string RecordStr;
      if (!parseTypeStr(RecordStr))
        return false;
      if (!consumeDelim())
        return false;
      if (!parseType(Out))
        return false;
      std::string Op = RecordStr + "::*";
      applyDeclaratorOp(Out, Op);
      return checkSplitSize(Out);
    }

    // Function type: fn$<Ret>$args$[<quals>$]<P1>...[$var]$end
    if (Tok.Text == "fn") {
      if (!consumeDelim())
        return false;
      SplitType Ret;
      if (!parseType(Ret))
        return false;
      if (!consumeDelimKeyword("args"))
        return false;
      std::string Sig;
      if (!parseSigBody(Sig))
        return false;
      Out.Left = std::move(Ret.Left);
      Out.Right = Sig + Ret.Right;
      Out.SuffixQual = false;
      return checkSplitSize(Out);
    }

    // Class / struct / union / enum type: type$<path>$end
    if (Tok.Text == "type") {
      if (!consumeDelim())
        return false;
      Out.Left.clear();
      Out.Right.clear();
      Out.SuffixQual = false;
      if (!parsePath(Out.Left, PF_StopOnEnd))
        return false;
      if (!consumeDelimKeyword("end"))
        return false;
      return checkSplitSize(Out);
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

  // Parse signature body right after `sig` or `args`:
  //   `$` [ <m_quals> `$` ]* [ <param-type> `$` ]* [ `var` `$` ] `end`
  bool parseSigBody(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;

    bool IsConst = false;
    bool IsVolatile = false;
    bool IsRestrict = false;
    bool IsLValueRef = false;
    bool IsRValueRef = false;
    bool IsNoexcept = false;
    bool IsExplicitThis = false;
    bool IsVariadic = false;

    std::string Params;
    size_t ParamCount = 0;
    bool SingleVoid = false;
    bool SeenParams = false;

    while (true) {
      size_t PrevPos = Pos;
      if (!consumeDelim())
        return false;

      Token Next;
      if (!peekTokenAt(Pos, Next))
        return false;

      if (Next.isKeyword("end")) {
        Pos = Next.EndPos;
        break;
      }

      if (!SeenParams && !IsVariadic && isMethodQualToken(Next)) {
        if (Next.Text == "m_const")
          IsConst = true;
        else if (Next.Text == "m_vol")
          IsVolatile = true;
        else if (Next.Text == "m_restr")
          IsRestrict = true;
        else if (Next.Text == "m_lref")
          IsLValueRef = true;
        else if (Next.Text == "m_rref")
          IsRValueRef = true;
        else if (Next.Text == "m_noexc")
          IsNoexcept = true;
        else if (Next.Text == "m_this")
          IsExplicitThis = true;
        Pos = Next.EndPos;
        if (Pos <= PrevPos)
          return false;
        continue;
      }

      if (IsVariadic)
        return false;

      if (Next.isKeyword("var")) {
        IsVariadic = true;
        Pos = Next.EndPos;
        if (Pos <= PrevPos)
          return false;
        continue;
      }

      SeenParams = true;
      std::string Param;
      if (!parseTypeStr(Param))
        return false;
      if (ParamCount == 0 && Param == "void" && !IsExplicitThis)
        SingleVoid = true;
      else
        SingleVoid = false;
      if (ParamCount > 0)
        Params += ", ";
      else if (IsExplicitThis)
        Params += "this ";
      Params += Param;
      ++ParamCount;
      if (Pos <= PrevPos || !checkSize(Params))
        return false;
    }

    if (ParamCount == 1 && SingleVoid && !IsVariadic)
      Params.clear();

    if (IsVariadic) {
      if (!Params.empty())
        Params += ", ";
      Params += "...";
    }

    Out.push_back('(');
    Out += Params;
    Out.push_back(')');
    if (IsConst)
      Out += " const";
    if (IsVolatile)
      Out += " volatile";
    if (IsRestrict)
      Out += " restrict";
    if (IsLValueRef)
      Out += " &";
    if (IsRValueRef)
      Out += " &&";
    if (IsNoexcept)
      Out += " noexcept";
    return checkSize(Out);
  }

  // Parse template argument list right after `tpl` or `pack`, up to and
  // consuming `$end`.
  bool parseTemplateArgList(std::string &Out, bool &First) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;

    while (true) {
      size_t PrevPos = Pos;
      if (!consumeDelim())
        return false;

      Token Next;
      if (!peekTokenAt(Pos, Next))
        return false;

      if (Next.isKeyword("end")) {
        Pos = Next.EndPos;
        return checkSize(Out);
      }

      if (Next.isKeyword("val")) {
        Pos = Next.EndPos;
        if (!consumeDelim())
          return false;
        std::string TypeStr;
        if (!parseTypeStr(TypeStr))
          return false;
        if (!consumeDelim())
          return false;
        Token ValTok;
        if (!readToken(ValTok))
          return false;
        std::string ValStr;
        if (!parseTemplateValueLiteral(ValTok, ValStr))
          return false;
        if (!First)
          Out += ", ";
        First = false;
        Out += formatValueTemplateArg(TypeStr, ValStr);
      } else if (Next.isKeyword("pack")) {
        Pos = Next.EndPos;
        if (!parseTemplateArgList(Out, First))
          return false;
      } else if (Next.isKeyword("tmpl")) {
        Pos = Next.EndPos;
        if (!consumeDelim())
          return false;
        std::string PathStr;
        if (!parsePath(PathStr, PF_StopOnEnd))
          return false;
        if (!consumeDelimKeyword("end"))
          return false;
        if (!First)
          Out += ", ";
        First = false;
        Out += PathStr;
      } else {
        std::string TypeStr;
        if (!parseTypeStr(TypeStr))
          return false;
        if (!First)
          Out += ", ";
        First = false;
        Out += TypeStr;
      }

      if (Pos <= PrevPos || !checkSize(Out))
        return false;
    }
  }

  // Parse `$tpl$<args>$end` starting right after `tpl`.
  bool parseTemplateArgsBody(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;

    std::string Args;
    bool First = true;
    if (!parseTemplateArgList(Args, First))
      return false;

    Out.push_back('<');
    Out += Args;
    Out.push_back('>');
    return checkSize(Out);
  }

  // Parse lambda body right after `lam`: `$<idx>$<sig>$end`.
  bool parseLambdaBody(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;

    if (!consumeDelim())
      return false;
    Token IdxTok;
    if (!readToken(IdxTok) || IdxTok.HadEscape ||
        !isUnsignedDigits(IdxTok.Text))
      return false;

    Out += "(lambda #";
    Out += IdxTok.Text;

    // Support both `lam$<idx>$sig$<sig>$end$end` and direct
    // `lam$<idx>$[<quals>$]<params>[$var]$end`.
    Token PeekSig;
    if (peekAfterDelim(PeekSig) && PeekSig.isKeyword("sig") &&
        PeekSig.FollowedByDelim) {
      Pos = PeekSig.EndPos;
      std::string Sig;
      if (!parseSigBody(Sig))
        return false;
      if (!consumeDelimKeyword("end"))
        return false;
      if (Sig != "()")
        Out += Sig;
      Out.push_back(')');
      return checkSize(Out);
    }

    std::string Sig;
    if (!parseSigBody(Sig))
      return false;
    if (Sig != "()")
      Out += Sig;
    Out.push_back(')');
    return checkSize(Out);
  }

  bool isPathStopToken(const Token &Tok, unsigned Flags) const {
    if (Tok.HadEscape)
      return false;
    if ((Flags & PF_StopOnEnd) && Tok.Text == "end")
      return true;
    if ((Flags & PF_StopOnSig) &&
        (Tok.Text == "sig" || Tok.Text == "ret") && Tok.FollowedByDelim)
      return true;
    if ((Flags & PF_StopOnAt) && Tok.Text == "at" && Tok.FollowedByDelim)
      return true;
    if ((Flags & PF_StopOnSub) && Tok.Text == "sub" && Tok.FollowedByDelim)
      return true;
    return false;
  }

  // Parse a `$`-separated scope/entity path (with optional `$tpl$<args>$end`
  // attached to any segment, plus `anon`/`anon_<hash>`, `loc$<fn>$end`,
  // `lam$<idx>$<sig>$end`, and optional special names).
  bool parsePath(std::string &Out, unsigned Flags, PathInfo *Info = nullptr) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;

    std::string LastSimpleName;
    bool HasAny = false;
    bool LastWasCtor = false;
    bool LastWasDtor = false;

    while (true) {
      if (HasAny) {
        if (!atDelim())
          break;
        Token Next;
        if (!peekAfterDelim(Next))
          return false;
        if (isPathStopToken(Next, Flags))
          break;

        // Template arguments attached to the preceding path element.
        if (Next.isKeyword("tpl") && Next.FollowedByDelim) {
          Token AfterTpl;
          if (peekTokenAt(Next.EndPos + 1, AfterTpl) &&
              canStartTemplateArgToken(AfterTpl)) {
            Pos = Next.EndPos;
            if (!parseTemplateArgsBody(Out))
              return false;
            continue;
          }
        }

        if (!consumeDelim())
          return false;
      }

      size_t PrevPos = Pos;
      Token Tok;
      if (!readToken(Tok))
        return false;

      LastWasCtor = false;
      LastWasDtor = false;
      std::string Elem;

      // Function-local scope: loc$<fn>$end
      if (Tok.isKeyword("loc") && Tok.FollowedByDelim) {
        Token AfterLoc;
        bool IsLocalScope =
            peekTokenAt(Tok.EndPos + 1, AfterLoc) &&
            !(AfterLoc.isKeyword("sig") && AfterLoc.FollowedByDelim) &&
            !(AfterLoc.isKeyword("tpl") && AfterLoc.FollowedByDelim);
        if (IsLocalScope) {
          if (!consumeDelim())
            return false;
          if (!parseNormalSymbol(Elem, /*StopOnEnd=*/true))
            return false;
          if (!consumeDelimKeyword("end"))
            return false;
          LastSimpleName.clear();
          if (HasAny)
            Out += "::";
          Out += Elem;
          HasAny = true;
          if (Pos <= PrevPos || !checkSize(Out))
            return false;
          continue;
        }
      }

      // Lambda closure type: lam$<idx>$<sig>$end
      if (Tok.isKeyword("lam") && Tok.FollowedByDelim) {
        Token AfterLam;
        if (peekTokenAt(Tok.EndPos + 1, AfterLam) && !AfterLam.HadEscape &&
            isUnsignedDigits(AfterLam.Text) && AfterLam.FollowedByDelim) {
          if (!parseLambdaBody(Elem))
            return false;
          LastSimpleName = Elem;
          if (HasAny)
            Out += "::";
          Out += Elem;
          HasAny = true;
          if (Pos <= PrevPos || !checkSize(Out))
            return false;
          continue;
        }
      }

      // Anonymous namespace: anon or anon_<hex> (must be followed by a member).
      if (!Tok.HadEscape && isAnonNamespaceText(Tok.Text) &&
          Tok.FollowedByDelim) {
        Token AfterAnon;
        bool HasMemberAfter =
            peekTokenAt(Tok.EndPos + 1, AfterAnon) &&
            !isPathStopToken(AfterAnon, Flags) &&
            !(AfterAnon.isKeyword("tpl") && AfterAnon.FollowedByDelim);
        if (HasMemberAfter) {
          Elem = "(anonymous namespace)";
          LastSimpleName.clear();
          if (HasAny)
            Out += "::";
          Out += Elem;
          HasAny = true;
          if (Pos <= PrevPos || !checkSize(Out))
            return false;
          continue;
        }
      }

      // Special member / operator names (§5.2)
      bool HandledSpecial = false;
      if ((Flags & PF_AllowSpecialNames) && !Tok.HadEscape) {
        if (Tok.Text == "ctor") {
          Elem = LastSimpleName.empty() ? "{ctor}" : LastSimpleName;
          LastWasCtor = true;
          HandledSpecial = true;
        } else if (Tok.Text == "dtor") {
          Elem = "~" + (LastSimpleName.empty() ? "{dtor}" : LastSimpleName);
          LastWasDtor = true;
          HandledSpecial = true;
        } else if (Tok.Text == "conv" && Tok.FollowedByDelim) {
          Token AfterConv;
          if (peekTokenAt(Tok.EndPos + 1, AfterConv) &&
              canStartTypeToken(AfterConv)) {
            if (!consumeDelim())
              return false;
            std::string ConvType;
            if (!parseTypeStr(ConvType))
              return false;
            if (!consumeDelimKeyword("end"))
              return false;
            Elem = "operator " + ConvType;
            LastSimpleName.clear();
            HandledSpecial = true;
          }
        } else if (Tok.Text == "lit" && Tok.FollowedByDelim) {
          Token AfterLit;
          if (peekTokenAt(Tok.EndPos + 1, AfterLit) &&
              !(AfterLit.isKeyword("sig") && AfterLit.FollowedByDelim)) {
            if (!consumeDelim())
              return false;
            Token Suffix;
            if (!readToken(Suffix))
              return false;
            Elem = "operator\"\" " + Suffix.Text;
            LastSimpleName.clear();
            HandledSpecial = true;
          }
        } else if (Tok.Text == "guide") {
          Elem = "<deduction guide>";
          LastSimpleName.clear();
          HandledSpecial = true;
        } else {
          std::string_view OpName = mapOperator(Tok.Text);
          if (!OpName.empty()) {
            Elem.assign(OpName);
            LastSimpleName.clear();
            HandledSpecial = true;
          }
        }
      }

      if (!HandledSpecial) {
        Elem = Tok.Text;
        LastSimpleName = Tok.Text;
      }

      if (HasAny)
        Out += "::";
      Out += Elem;
      HasAny = true;

      if (Pos <= PrevPos || !checkSize(Out))
        return false;
    }

    if (!HasAny)
      return false;
    if (Info) {
      Info->EndsWithCtor = LastWasCtor;
      Info->EndsWithDtor = LastWasDtor;
    }
    return checkSize(Out);
  }

  // Parse normal symbol body (without leading `N$`):
  //   <path> [ $tpl$<args>$end ] [ $sig$<sig>$end ]
  bool parseNormalSymbol(std::string &Out, bool StopOnEnd = false) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;

    unsigned Flags = PF_AllowSpecialNames | PF_StopOnSig;
    if (StopOnEnd)
      Flags |= PF_StopOnEnd;

    PathInfo Info;
    if (!parsePath(Out, Flags, &Info))
      return false;

    Token Next;
    std::string RetType;
    if (peekAfterDelim(Next) && Next.isKeyword("ret") && Next.FollowedByDelim) {
      Pos = Next.EndPos;
      if (!consumeDelim())
        return false;
      if (!parseTypeStr(RetType))
        return false;
    }

    if (peekAfterDelim(Next) && Next.isKeyword("sig") && Next.FollowedByDelim) {
      Pos = Next.EndPos;
      std::string Sig;
      if (!parseSigBody(Sig))
        return false;
      if (!RetType.empty())
        Out = RetType + " " + Out + Sig;
      else
        Out += Sig;
      return checkSize(Out);
    }

    if (!RetType.empty())
      Out = RetType + " " + Out;

    if (Info.EndsWithCtor || Info.EndsWithDtor)
      Out += "()";

    return checkSize(Out);
  }

  // Parse thunk adjustment up to `$ret$` or `$to$`:
  //   - `<signed>`
  //   - `nv$<signed>`
  //   - `v$<signed>$<signed>`
  //   - `<signed>$v$<signed>` / `<signed>$vcall$<signed>` / `<signed>$vbase$<signed>`
  //   - `nv$<signed>$v$<signed>` (or `vcall`/`vbase`)
  bool parseThunkAdj(ThunkAdj &Adj) {
    Token First;
    if (!readToken(First) || First.HadEscape)
      return false;

    if (First.Text == "v") {
      if (!consumeDelim())
        return false;
      Token NVTok;
      if (!readToken(NVTok) || !parseSignedToken(NVTok, Adj.NonVirtual))
        return false;
      if (!consumeDelim())
        return false;
      Token VTok;
      if (!readToken(VTok) || !parseSignedToken(VTok, Adj.Virtual))
        return false;
      Adj.HasVirtual = true;
      return true;
    }

    if (First.Text == "nv") {
      if (!consumeDelim())
        return false;
      Token NVTok;
      if (!readToken(NVTok) || !parseSignedToken(NVTok, Adj.NonVirtual))
        return false;
    } else {
      if (!parseSignedToken(First, Adj.NonVirtual))
        return false;
    }

    Token Next;
    if (peekAfterDelim(Next) && !Next.HadEscape &&
        (Next.Text == "v" || Next.Text == "vc" || Next.Text == "vb" ||
         Next.Text == "vcall" || Next.Text == "vbase")) {
      Pos = Next.EndPos;
      if (!consumeDelim())
        return false;
      Token VTok;
      if (!readToken(VTok) || !parseSignedToken(VTok, Adj.Virtual))
        return false;
      Adj.HasVirtual = true;
    }

    return true;
  }

  // Parse module name for `N$mod$<module-name>`: `$`-separated segments joined
  // with `.`.
  bool parseModuleName(std::string &Out) {
    bool First = true;
    while (true) {
      if (!First) {
        if (!atDelim())
          break;
        if (!consumeDelim())
          return false;
      }
      size_t PrevPos = Pos;
      Token Part;
      if (!readToken(Part))
        return false;
      if (!First)
        Out.push_back('.');
      Out += Part.Text;
      First = false;
      if (Pos <= PrevPos || !checkSize(Out))
        return false;
    }
    return !First && checkSize(Out);
  }

  bool isFollowedByNormalSuffix(const Token &PrefixTok) const {
    if (!PrefixTok.FollowedByDelim)
      return true;
    Token Next;
    if (!peekTokenAt(PrefixTok.EndPos + 1, Next))
      return false;
    if (Next.isKeyword("sig") && Next.FollowedByDelim)
      return true;
    if (Next.isKeyword("tpl") && Next.FollowedByDelim) {
      Token AfterTpl;
      if (peekTokenAt(Next.EndPos + 1, AfterTpl) &&
          canStartTemplateArgToken(AfterTpl))
        return true;
    }
    return false;
  }

  bool parseTopLevel(std::string &Out) {
    if (Input.size() < 3 || Input[0] != 'N' || Input[1] != '$')
      return false;
    Pos = 2;

    Token Head;
    if (!peekTokenAt(Pos, Head))
      return false;

    if (!Head.HadEscape && !isFollowedByNormalSuffix(Head)) {
      if (Head.Text == "vt") {
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        std::string Type;
        if (!parsePath(Type, PF_None))
          return false;
        Out = "vtable for " + Type;
      } else if (Head.Text == "vc") {
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        std::string Derived;
        if (!parsePath(Derived, PF_StopOnAt))
          return false;
        if (!consumeDelimKeyword("at") || !consumeDelim())
          return false;
        Token OffTok;
        std::string Offset;
        if (!readToken(OffTok) || !parseSignedToken(OffTok, Offset))
          return false;
        if (!consumeDelimKeyword("for") || !consumeDelim())
          return false;
        std::string Base;
        if (!parsePath(Base, PF_None))
          return false;
        Out = "construction vtable for " + Base + "-in-" + Derived;
      } else if (Head.Text == "vb" || Head.Text == "vcall") {
        bool IsVCall = (Head.Text == "vcall");
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        std::string Type;
        if (!parsePath(Type, PF_StopOnSub))
          return false;
        std::string SubIdx;
        if (consumeDelimKeyword("sub")) {
          if (!consumeDelim())
            return false;
          Token IdxTok;
          if (!readToken(IdxTok) || IdxTok.HadEscape ||
              !isUnsignedDigits(IdxTok.Text))
            return false;
          SubIdx = IdxTok.Text;
        }
        Out = (IsVCall ? "vcall offsets for " : "vbase offsets for ") + Type;
        if (!SubIdx.empty())
          Out += " (subobject #" + SubIdx + ")";
      } else if (Head.Text == "subvt") {
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        std::string Type;
        if (!parsePath(Type, PF_None))
          return false;
        Out = "construction vtable array for " + Type;
      } else if (Head.Text == "ti") {
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        std::string Type;
        if (!parseTypeStr(Type))
          return false;
        Out = "typeinfo for " + Type;
      } else if (Head.Text == "tb") {
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        std::string Type;
        if (!parsePath(Type, PF_None))
          return false;
        Out = "typeinfo bases for " + Type;
      } else if (Head.Text == "ts") {
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        std::string Type;
        if (!parseTypeStr(Type))
          return false;
        Out = "typeinfo name for " + Type;
      } else if (Head.Text == "gate") {
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        std::string Sym;
        if (!parsePath(Sym, PF_AllowSpecialNames))
          return false;
        Out = "initialization gate for " + Sym;
      } else if (Head.Text == "init") {
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        std::string Sym;
        if (!parsePath(Sym, PF_AllowSpecialNames))
          return false;
        Out = "dynamic initializer for " + Sym;
      } else if (Head.Text == "fini") {
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        std::string Sym;
        if (!parsePath(Sym, PF_AllowSpecialNames))
          return false;
        Out = "dynamic exit stub for " + Sym;
      } else if (Head.Text == "tmp") {
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        Token IdxTok;
        if (!readToken(IdxTok) || IdxTok.HadEscape ||
            !isUnsignedDigits(IdxTok.Text))
          return false;
        if (!consumeDelim())
          return false;
        std::string Sym;
        if (!parsePath(Sym, PF_AllowSpecialNames))
          return false;
        Out = "reference temporary #" + IdxTok.Text + " for " + Sym;
      } else if (Head.Text == "tls_init") {
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        std::string Sym;
        if (!parsePath(Sym, PF_AllowSpecialNames))
          return false;
        Out = "TLS init function for " + Sym;
      } else if (Head.Text == "tls_get") {
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        std::string Sym;
        if (!parsePath(Sym, PF_AllowSpecialNames))
          return false;
        Out = "TLS wrapper function for " + Sym;
      } else if (Head.Text == "thunk") {
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        ThunkAdj ThisAdj;
        if (!parseThunkAdj(ThisAdj))
          return false;
        bool HasRet = false;
        ThunkAdj RetAdj;
        if (consumeDelimKeyword("ret")) {
          HasRet = true;
          if (!consumeDelim())
            return false;
          if (!parseThunkAdj(RetAdj))
            return false;
        }
        if (!consumeDelimKeyword("to") || !consumeDelim())
          return false;
        std::string Target;
        if (!parseNormalSymbol(Target))
          return false;
        Out = "thunk to " + Target + " [this=" + ThisAdj.NonVirtual;
        if (ThisAdj.HasVirtual)
          Out += ", vcall=" + ThisAdj.Virtual;
        if (HasRet) {
          Out += ", return=" + RetAdj.NonVirtual;
          if (RetAdj.HasVirtual)
            Out += ", vbase=" + RetAdj.Virtual;
        }
        Out.push_back(']');
      } else if (Head.Text == "mod") {
        Pos = Head.EndPos;
        if (!consumeDelim())
          return false;
        std::string Mod;
        if (!parseModuleName(Mod))
          return false;
        Out = "initializer for module " + Mod;
      } else {
        if (!parseNormalSymbol(Out))
          return false;
      }
    } else {
      if (!parseNormalSymbol(Out))
        return false;
    }

    return eof() && !Out.empty() && checkSize(Out);
  }

public:
  explicit NocturneDemangler(std::string_view Mangled) : Input(Mangled) {}

  bool demangle(std::string &Out) { return parseTopLevel(Out); }
};

} // namespace

char *llvm::nocturneDemangle(std::string_view MangledName) {
  if (MangledName.size() < 3 || MangledName[0] != 'N' || MangledName[1] != '$')
    return nullptr;

  std::string Out;
  {
    NocturneDemangler D(MangledName);
    if (!D.demangle(Out))
      return nullptr;
  }

  char *Buf = static_cast<char *>(std::malloc(Out.size() + 1));
  if (!Buf)
    return nullptr;
  std::memcpy(Buf, Out.data(), Out.size());
  Buf[Out.size()] = '\0';
  return Buf;
}
