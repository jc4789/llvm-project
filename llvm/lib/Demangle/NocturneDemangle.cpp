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
/// ABI (_N... symbol mangling, see docs/nocturne-cxx-abi.md §5).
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

class NocturneDemangler {
  static constexpr size_t MaxRecursionDepth = 256;
  static constexpr size_t MaxOutputSize = 1024 * 1024;
  static constexpr size_t MaxBacktracks = 64;

  std::string_view Input;
  size_t Pos = 0;
  size_t Depth = 0;
  size_t OpenEDepth = 0;
  size_t Backtracks = 0;
  bool GreedyCVQualifiers = false;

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

  struct OpenEGuard {
    size_t &Count;

    explicit OpenEGuard(size_t &C) : Count(C) { ++Count; }
    ~OpenEGuard() { --Count; }
  };

  static bool isDigit(char C) { return C >= '0' && C <= '9'; }
  static bool isNonZeroDigit(char C) { return C >= '1' && C <= '9'; }
  static bool isValidIdentChar(char C) { return C >= 0x21 && C <= 0x7e; }

  bool eof() const { return Pos >= Input.size(); }

  size_t remaining() const {
    return Pos < Input.size() ? Input.size() - Pos : 0;
  }

  char peek(size_t Offset = 0) const {
    return (Pos + Offset < Input.size()) ? Input[Pos + Offset] : '\0';
  }

  bool startsWith(std::string_view Prefix) const {
    return remaining() >= Prefix.size() &&
           Input.substr(Pos, Prefix.size()) == Prefix;
  }

  bool consume(char C) {
    if (eof() || Input[Pos] != C)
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

  bool canStartTypeAt(size_t Offset = 0) const {
    char C = peek(Offset);
    switch (C) {
    case 'v':
    case 'b':
    case 'c':
    case 'a':
    case 'h':
    case 's':
    case 't':
    case 'i':
    case 'j':
    case 'l':
    case 'm':
    case 'x':
    case 'y':
    case 'n':
    case 'o':
    case 'w':
    case 'u':
    case 'f':
    case 'd':
    case 'e':
    case 'P':
    case 'R':
    case 'O':
    case 'Q':
    case 'A':
    case 'M':
    case 'G':
    case 'C':
      return true;
    case 'D': {
      char Next = peek(Offset + 1);
      return Next == 'n' || Next == 'a';
    }
    default:
      return false;
    }
  }

  bool canStartEntity() const {
    if (eof())
      return false;
    char C = peek();
    if (isNonZeroDigit(C))
      return true;
    if (C == 'K') {
      char N = peek(1);
      return N == '1' || N == '2' || N == '3';
    }
    if (C == 'D') {
      char N = peek(1);
      return N == '0' || N == '1' || N == '2' || N == '3';
    }
    if (C == 'O')
      return remaining() >= 3;
    if (startsWith("UL"))
      return true;
    return false;
  }

  bool parseUnsigned(uint64_t &Out) {
    if (eof() || !isDigit(peek()))
      return false;
    uint64_t Val = 0;
    while (!eof() && isDigit(peek())) {
      uint64_t D = static_cast<uint64_t>(Input[Pos] - '0');
      if (Val > (std::numeric_limits<uint64_t>::max() - D) / 10)
        return false;
      Val = Val * 10 + D;
      ++Pos;
    }
    Out = Val;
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

  bool parseSignedStr(std::string &Out) {
    bool Neg = consume('n');
    if (eof() || !isDigit(peek()))
      return false;
    if (Neg)
      Out.push_back('-');
    return parseUnsignedStr(Out);
  }

  bool parseIdentifier(std::string &Out) {
    if (eof() || !isNonZeroDigit(peek()))
      return false;
    uint64_t Len = 0;
    if (!parseUnsigned(Len) || Len == 0 || Len > remaining())
      return false;
    size_t N = static_cast<size_t>(Len);
    for (size_t I = 0; I < N; ++I) {
      if (!isValidIdentChar(Input[Pos + I]))
        return false;
    }
    Out.append(Input.substr(Pos, N));
    Pos += N;
    return checkSize(Out);
  }

  // Parse operator name after leading 'O': either OC<type> or O<2-char>.
  bool parseOperator(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;
    if (!consume('O'))
      return false;
    if (consume('C')) {
      std::string ConvType;
      if (!parseTypeStr(ConvType))
        return false;
      Out += "operator ";
      Out += ConvType;
      return checkSize(Out);
    }
    if (remaining() < 2)
      return false;
    std::string_view Code = Input.substr(Pos, 2);
    Pos += 2;

    if (Code == "li") {
      std::string LitIdent;
      if (!parseIdentifier(LitIdent))
        return false;
      Out += "operator\"\" ";
      Out += LitIdent;
      return checkSize(Out);
    }

    std::string_view Name;
    if (Code == "nw")
      Name = "operator new";
    else if (Code == "na")
      Name = "operator new[]";
    else if (Code == "dl")
      Name = "operator delete";
    else if (Code == "da")
      Name = "operator delete[]";
    else if (Code == "pl" || Code == "ps")
      Name = "operator+";
    else if (Code == "mi" || Code == "ng")
      Name = "operator-";
    else if (Code == "ml" || Code == "de")
      Name = "operator*";
    else if (Code == "dv")
      Name = "operator/";
    else if (Code == "rm")
      Name = "operator%";
    else if (Code == "an" || Code == "ad")
      Name = "operator&";
    else if (Code == "or")
      Name = "operator|";
    else if (Code == "eo")
      Name = "operator^";
    else if (Code == "co")
      Name = "operator~";
    else if (Code == "nt")
      Name = "operator!";
    else if (Code == "as")
      Name = "operator=";
    else if (Code == "lt")
      Name = "operator<";
    else if (Code == "gt")
      Name = "operator>";
    else if (Code == "eq")
      Name = "operator==";
    else if (Code == "ne")
      Name = "operator!=";
    else if (Code == "le")
      Name = "operator<=";
    else if (Code == "ge")
      Name = "operator>=";
    else if (Code == "ss")
      Name = "operator<=>";
    else if (Code == "ls")
      Name = "operator<<";
    else if (Code == "rs")
      Name = "operator>>";
    else if (Code == "aa")
      Name = "operator&&";
    else if (Code == "oo")
      Name = "operator||";
    else if (Code == "pp")
      Name = "operator++";
    else if (Code == "mm")
      Name = "operator--";
    else if (Code == "cm")
      Name = "operator,";
    else if (Code == "pm")
      Name = "operator->*";
    else if (Code == "pt")
      Name = "operator->";
    else if (Code == "cl")
      Name = "operator()";
    else if (Code == "ix")
      Name = "operator[]";
    else if (Code == "aw")
      Name = "operator co_await";
    else if (Code == "pL")
      Name = "operator+=";
    else if (Code == "mI")
      Name = "operator-=";
    else if (Code == "mL")
      Name = "operator*=";
    else if (Code == "dV")
      Name = "operator/=";
    else if (Code == "rM")
      Name = "operator%=";
    else if (Code == "aN")
      Name = "operator&=";
    else if (Code == "oR")
      Name = "operator|=";
    else if (Code == "eO")
      Name = "operator^=";
    else if (Code == "lS")
      Name = "operator<<=";
    else if (Code == "rS")
      Name = "operator>>=";
    else if (Code == "qu")
      Name = "operator?";
    else
      return false;

    Out.append(Name);
    return checkSize(Out);
  }

  // Parse lambda: UL <index> _ <sig> E
  bool parseLambda(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;
    if (!consume("UL"))
      return false;
    OpenEGuard EG(OpenEDepth);

    std::string Index;
    if (!parseUnsignedStr(Index))
      return false;
    if (!consume('_'))
      return false;

    Out += "(lambda #";
    Out += Index;

    if (consume('E')) {
      Out.push_back(')');
      return checkSize(Out);
    }

    if (peek() == 'F') {
      std::string Sig;
      if (!parseFnSig(Sig))
        return false;
      if (!consume('E'))
        return false;
      Out += Sig;
      Out.push_back(')');
      return checkSize(Out);
    }

    // Parameter types directly terminated by 'E' (with optional 'Z' variadic).
    std::string Params;
    size_t Count = 0;
    bool IsVariadic = false;
    while (!eof() && peek() != 'E') {
      size_t PrevPos = Pos;
      if (consume('Z')) {
        IsVariadic = true;
        break;
      }
      std::string Param;
      if (!parseTypeStr(Param))
        return false;
      if (Count > 0)
        Params += ", ";
      Params += Param;
      ++Count;
      if (Pos == PrevPos || !checkSize(Params))
        return false;
    }
    if (!consume('E'))
      return false;
    if (IsVariadic) {
      if (!Params.empty())
        Params += ", ";
      Params += "...";
    }
    Out.push_back('(');
    Out += Params;
    Out += "))";
    return checkSize(Out);
  }

  // Parse function-local scope: L <fn-mangling> E
  bool parseLocalScope(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;
    if (!consume('L'))
      return false;
    OpenEGuard EG(OpenEDepth);

    // Accept optional _N prefix inside L...E.
    consume("_N");

    if (!parseNormalSymbol(Out))
      return false;
    if (!consume('E'))
      return false;
    return checkSize(Out);
  }

  // Parse a single entity (identifier, ctor, dtor, operator, lambda).
  bool parseEntity(std::string &Out, std::string &LastSimpleName,
                   bool AllowSpecialNames) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;
    if (eof())
      return false;

    if (isNonZeroDigit(peek())) {
      std::string Ident;
      if (!parseIdentifier(Ident))
        return false;
      LastSimpleName = Ident;
      Out += Ident;
      return checkSize(Out);
    }

    if (startsWith("UL")) {
      std::string Lam;
      if (!parseLambda(Lam))
        return false;
      LastSimpleName = Lam;
      Out += Lam;
      return checkSize(Out);
    }

    if (!AllowSpecialNames)
      return false;

    if (startsWith("K1") || startsWith("K2") || startsWith("K3")) {
      Pos += 2;
      Out += LastSimpleName.empty() ? "{ctor}" : LastSimpleName;
      return checkSize(Out);
    }

    if (startsWith("D0") || startsWith("D1") || startsWith("D2") ||
        startsWith("D3")) {
      Pos += 2;
      Out.push_back('~');
      Out += LastSimpleName.empty() ? "{dtor}" : LastSimpleName;
      return checkSize(Out);
    }

    if (peek() == 'O') {
      return parseOperator(Out);
    }

    return false;
  }

  // Parse scope sequence: S <elem>... E
  bool parseScopeSeq(std::string &Out, std::string &LastSimpleName,
                     bool AllowSpecialNames) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;
    if (!consume('S'))
      return false;
    OpenEGuard EG(OpenEDepth);

    bool HasAny = false;
    while (!eof() && peek() != 'E') {
      size_t PrevPos = Pos;
      std::string Elem;

      if (consume('A')) {
        Elem = "(anonymous namespace)";
      } else if (peek() == 'L') {
        if (!parseLocalScope(Elem))
          return false;
      } else if (startsWith("UL")) {
        if (!parseLambda(Elem))
          return false;
        LastSimpleName = Elem;
      } else {
        if (!parseEntity(Elem, LastSimpleName, AllowSpecialNames))
          return false;
      }

      if (peek() == 'T') {
        if (!parseTemplateArgs(Elem))
          return false;
      }

      if (HasAny)
        Out += "::";
      Out += Elem;
      HasAny = true;

      if (Pos == PrevPos || !checkSize(Out))
        return false;
    }

    if (!HasAny || !consume('E'))
      return false;
    return checkSize(Out);
  }

  // Parse a type path (for vtables, VTT, RTTI bases, class types, template
  // template args). Does not consume constructors/destructors/operators.
  bool parseTypePath(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;
    if (eof())
      return false;

    std::string LastSimpleName;
    bool HasPrefix = false;

    if (peek() == 'S') {
      if (!parseScopeSeq(Out, LastSimpleName, /*AllowSpecialNames=*/false))
        return false;

      // Support both S<scope><type>E and S<scope>E<type>[<targs>].
      if (isNonZeroDigit(peek()) || startsWith("UL")) {
        std::string Tail;
        if (!parseEntity(Tail, LastSimpleName, /*AllowSpecialNames=*/false))
          return false;
        if (peek() == 'T') {
          if (!parseTemplateArgs(Tail))
            return false;
        }
        Out += "::";
        Out += Tail;
      } else if (peek() == 'T') {
        if (!parseTemplateArgs(Out))
          return false;
      }
      return checkSize(Out);
    }

    // Standalone scope prefixes (A, L...E, UL...E).
    while (!eof() && (peek() == 'A' || peek() == 'L' || startsWith("UL"))) {
      size_t PrevPos = Pos;
      std::string Elem;
      bool IsLambda = false;

      if (consume('A')) {
        Elem = "(anonymous namespace)";
      } else if (peek() == 'L') {
        if (!parseLocalScope(Elem))
          return false;
      } else {
        if (!parseLambda(Elem))
          return false;
        LastSimpleName = Elem;
        IsLambda = true;
      }

      if (HasPrefix)
        Out += "::";
      Out += Elem;
      HasPrefix = true;

      if (IsLambda && !isNonZeroDigit(peek()) && peek() != 'A' &&
          peek() != 'L' && !startsWith("UL")) {
        if (peek() == 'T') {
          if (!parseTemplateArgs(Out))
            return false;
        }
        return checkSize(Out);
      }

      if (Pos == PrevPos || !checkSize(Out))
        return false;
    }

    if (isNonZeroDigit(peek())) {
      std::string Ident;
      if (!parseIdentifier(Ident))
        return false;
      if (peek() == 'T') {
        if (!parseTemplateArgs(Ident))
          return false;
      }
      if (HasPrefix)
        Out += "::";
      Out += Ident;
      return checkSize(Out);
    }

    return HasPrefix && checkSize(Out);
  }

  // Parse a qualified entity name: <scope> <entity> [<template-args>]
  bool parseEntityName(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;
    if (eof())
      return false;

    std::string LastSimpleName;
    bool HasPrefix = false;

    if (peek() == 'S') {
      if (!parseScopeSeq(Out, LastSimpleName, /*AllowSpecialNames=*/true))
        return false;

      // Support both S<scope>E<entity>[<targs>] and S<scope><entity>E[<targs>].
      if (canStartEntity()) {
        std::string Entity;
        if (!parseEntity(Entity, LastSimpleName, /*AllowSpecialNames=*/true))
          return false;
        if (peek() == 'T') {
          if (!parseTemplateArgs(Entity))
            return false;
        }
        Out += "::";
        Out += Entity;
      } else if (peek() == 'T') {
        if (!parseTemplateArgs(Out))
          return false;
      }
      return checkSize(Out);
    }

    // Standalone scope prefixes before entity (A, L...E, UL...E).
    while (!eof() && (peek() == 'A' || peek() == 'L' || startsWith("UL"))) {
      size_t PrevPos = Pos;
      std::string Elem;
      bool IsLambda = false;

      if (consume('A')) {
        Elem = "(anonymous namespace)";
      } else if (peek() == 'L') {
        if (!parseLocalScope(Elem))
          return false;
      } else {
        if (!parseLambda(Elem))
          return false;
        LastSimpleName = Elem;
        IsLambda = true;
      }

      if (HasPrefix)
        Out += "::";
      Out += Elem;
      HasPrefix = true;

      // If this lambda is itself the final entity (no following scope/entity).
      if (IsLambda && !canStartEntity() && peek() != 'A' && peek() != 'L') {
        if (peek() == 'T') {
          if (!parseTemplateArgs(Out))
            return false;
        }
        return checkSize(Out);
      }

      if (Pos == PrevPos || !checkSize(Out))
        return false;
    }

    if (!canStartEntity())
      return false;

    std::string Entity;
    if (!parseEntity(Entity, LastSimpleName, /*AllowSpecialNames=*/true))
      return false;
    if (peek() == 'T') {
      if (!parseTemplateArgs(Entity))
        return false;
    }
    if (HasPrefix)
      Out += "::";
    Out += Entity;
    return checkSize(Out);
  }

  // Parse normal symbol body (without _N prefix):
  // <entity-name> [ <fn-sig> | G <ret-type> <fn-sig> ]
  bool parseNormalSymbol(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;

    std::string Name;
    if (!parseEntityName(Name))
      return false;

    if (peek() == 'F') {
      std::string Sig;
      if (!parseFnSig(Sig))
        return false;
      Out += Name;
      Out += Sig;
      return checkSize(Out);
    }

    if (consume('G')) {
      SplitType Ret;
      if (!parseType(Ret))
        return false;
      std::string Sig;
      if (!parseFnSig(Sig))
        return false;
      Out += Ret.Left;
      if (!Ret.Left.empty() && Ret.Left.back() != ' ' &&
          Ret.Left.back() != '(')
        Out.push_back(' ');
      Out += Name;
      Out += Sig;
      Out += Ret.Right;
      return checkSize(Out);
    }

    Out += Name;
    return checkSize(Out);
  }

  // Format a non-type integer template argument: I <type> <val> _
  static std::string formatIntTemplateArg(const std::string &TypeStr,
                                          const std::string &ValStr) {
    if (TypeStr == "bool") {
      if (ValStr == "0")
        return "false";
      if (ValStr == "1")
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

  // Parse template argument list up to and consuming closing 'E'.
  // OpenEDepth already counts the current T...E or P...E construct.
  bool parseTemplateArgList(std::string &Out, bool &First) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;

    while (!eof()) {
      if (consume('E'))
        return true;

      size_t PrevPos = Pos;
      char C = peek();

      if (C == 'I') {
        // Non-type integer constant: I <type> <val> _
        ++Pos;
        std::string TypeStr;
        if (!parseTypeStr(TypeStr))
          return false;
        std::string ValStr;
        if (!parseSignedStr(ValStr))
          return false;
        if (!consume('_'))
          return false;
        if (!First)
          Out += ", ";
        First = false;
        Out += formatIntTemplateArg(TypeStr, ValStr);
      } else if (C == 'N') {
        // Null pointer constant: N <type>
        ++Pos;
        std::string TypeStr;
        if (!parseTypeStr(TypeStr))
          return false;
        if (!First)
          Out += ", ";
        First = false;
        if (TypeStr == "nullptr_t")
          Out += "nullptr";
        else
          Out += "(" + TypeStr + ")nullptr";
      } else if (C == 'X') {
        // Template template argument: X <path>
        ++Pos;
        std::string PathStr;
        if (!parseTypePath(PathStr))
          return false;
        if (!First)
          Out += ", ";
        First = false;
        Out += PathStr;
      } else if (C == 'P') {
        // Disambiguate pointer type (P <type>) vs argument pack (P <arg>... E).
        char Next = peek(1);
        if (Next == 'E' || Next == 'I' || Next == 'N' || Next == 'X') {
          ++Pos;
          OpenEGuard PackEG(OpenEDepth);
          if (!parseTemplateArgList(Out, First))
            return false;
        } else {
          // Try pointer type first; backtrack to pack if it fails or leaves
          // excess closing 'E' tokens beyond the enclosing OpenEDepth - 1.
          size_t SavedPos = Pos;
          size_t SavedLen = Out.size();
          bool SavedFirst = First;

          bool PtrOk = false;
          std::string PtrType;
          if (parseTypeStr(PtrType)) {
            if (!First)
              Out += ", ";
            First = false;
            Out += PtrType;
            if (checkSize(Out) && parseTemplateArgList(Out, First)) {
              size_t TrailingEs = 0;
              while (peek(TrailingEs) == 'E')
                ++TrailingEs;
              size_t OuterOpenEs = OpenEDepth > 0 ? OpenEDepth - 1 : 0;
              bool ValidContinuation = TrailingEs <= OuterOpenEs;
              if (ValidContinuation && OuterOpenEs == 0 && !eof()) {
                char After = peek();
                if (After != 'F' && After != 'G' && After != '_')
                  ValidContinuation = false;
              }
              if (ValidContinuation)
                PtrOk = true;
            }
          }

          if (PtrOk)
            return true;

          if (Backtracks >= MaxBacktracks)
            return false;
          ++Backtracks;

          Pos = SavedPos;
          Out.resize(SavedLen);
          First = SavedFirst;

          // Parse as argument pack: P <arg>... E
          if (!consume('P'))
            return false;
          OpenEGuard PackEG(OpenEDepth);
          if (!parseTemplateArgList(Out, First))
            return false;
        }
      } else {
        std::string TypeStr;
        if (!parseTypeStr(TypeStr))
          return false;
        if (!First)
          Out += ", ";
        First = false;
        Out += TypeStr;
      }

      if (Pos == PrevPos || !checkSize(Out))
        return false;
    }

    return false;
  }

  // Parse template arguments: T <arg>... E
  bool parseTemplateArgs(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;
    if (!consume('T'))
      return false;
    OpenEGuard EG(OpenEDepth);

    std::string Args;
    bool First = true;
    if (!parseTemplateArgList(Args, First))
      return false;

    Out.push_back('<');
    Out += Args;
    Out.push_back('>');
    return checkSize(Out);
  }

  // Parse function signature: F [ <cv-ref-noexcept> ] <param-types>... [ Z ] E
  bool parseFnSig(std::string &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;
    if (!consume('F'))
      return false;
    OpenEGuard EG(OpenEDepth);

    bool IsConst = false;
    bool IsVolatile = false;
    bool IsRestrict = false;
    bool IsLValueRef = false;
    bool IsRValueRef = false;
    bool IsNoexcept = false;

    // Optional Q-prefixed method qualifiers (top-level param cv-qualifiers are
    // stripped in C++, so leading Q inside F...E unambiguously introduces
    // method qualifiers).
    if (consume('Q')) {
      // Check for explicit '_'-terminated qualifier block (e.g. Qc_, QcvRN_).
      size_t Scan = 0;
      bool HasUnderscore = false;
      while (Scan < 6 && Pos + Scan < Input.size()) {
        char Ch = Input[Pos + Scan];
        if (Ch == '_') {
          HasUnderscore = (Scan > 0);
          break;
        }
        if (Ch == 'c' || Ch == 'v' || Ch == 'r' || Ch == 'L' || Ch == 'R' ||
            Ch == 'O' || Ch == 'N' || Ch == 'X') {
          ++Scan;
        } else {
          break;
        }
      }

      if (HasUnderscore) {
        for (size_t I = 0; I < Scan; ++I) {
          char Ch = Input[Pos + I];
          if (Ch == 'c')
            IsConst = true;
          else if (Ch == 'v')
            IsVolatile = true;
          else if (Ch == 'r')
            IsRestrict = true;
          else if (Ch == 'L' || Ch == 'R')
            IsLValueRef = true;
          else if (Ch == 'O')
            IsRValueRef = true;
          else if (Ch == 'N' || Ch == 'X')
            IsNoexcept = true;
        }
        Pos += Scan + 1;
      } else {
        bool ConsumedAny = false;
        while (!eof()) {
          char Ch = peek();
          if (Ch == 'c' && !IsConst && !IsVolatile && !IsRestrict) {
            IsConst = true;
            ++Pos;
            ConsumedAny = true;
          } else if (Ch == 'v' && !IsVolatile && !IsRestrict) {
            IsVolatile = true;
            ++Pos;
            ConsumedAny = true;
          } else if (Ch == 'r' && !IsRestrict) {
            IsRestrict = true;
            ++Pos;
            ConsumedAny = true;
          } else if (Ch == 'L' && !IsLValueRef && !IsRValueRef) {
            IsLValueRef = true;
            ++Pos;
            ConsumedAny = true;
          } else if ((Ch == 'N' || Ch == 'X') && !IsNoexcept) {
            IsNoexcept = true;
            ++Pos;
            ConsumedAny = true;
          } else {
            break;
          }
        }
        if (!ConsumedAny)
          return false;
      }
    }

    // Optional standalone method qualifiers that cannot start a <type>.
    while (!eof()) {
      char Ch = peek();
      if (Ch == 'K' && !IsConst) {
        IsConst = true;
        ++Pos;
      } else if (Ch == 'V' && !IsVolatile) {
        IsVolatile = true;
        ++Pos;
      } else if (Ch == 'L' && !IsLValueRef && !IsRValueRef) {
        IsLValueRef = true;
        ++Pos;
      } else if ((Ch == 'N' || Ch == 'X') && !IsNoexcept) {
        IsNoexcept = true;
        ++Pos;
      } else if (Ch == 'R' && !IsLValueRef && !IsRValueRef &&
                 (peek(1) == 'E' || peek(1) == 'Z' || peek(1) == 'N' ||
                  peek(1) == 'X')) {
        IsLValueRef = true;
        ++Pos;
      } else if (Ch == 'O' && !IsLValueRef && !IsRValueRef &&
                 (peek(1) == 'E' || peek(1) == 'Z' || peek(1) == 'N' ||
                  peek(1) == 'X')) {
        IsRValueRef = true;
        ++Pos;
      } else {
        break;
      }
    }

    std::string Params;
    size_t ParamCount = 0;
    bool SingleVoid = false;
    bool IsVariadic = false;

    while (!eof() && peek() != 'E') {
      size_t PrevPos = Pos;
      if (consume('Z')) {
        IsVariadic = true;
        break;
      }
      std::string Param;
      if (!parseTypeStr(Param))
        return false;
      if (ParamCount == 0 && Param == "void")
        SingleVoid = true;
      else
        SingleVoid = false;
      if (ParamCount > 0)
        Params += ", ";
      Params += Param;
      ++ParamCount;
      if (Pos == PrevPos || !checkSize(Params))
        return false;
    }

    if (!consume('E'))
      return false;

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
      T.Left = Quals + " " + T.Left;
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
      if (!T.Left.empty() && T.Left.back() != ' ' && T.Left.back() != '(')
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

  bool parseTypeStr(std::string &Out) {
    SplitType T;
    if (!parseType(T))
      return false;
    Out += T.Left;
    Out += T.Right;
    return checkSize(Out);
  }

  bool parseType(SplitType &Out) {
    DepthGuard DG(Depth);
    if (!DG.Ok)
      return false;
    if (eof())
      return false;

    // Multi-character builtin types first.
    if (consume("f16")) {
      Out.Left = "_Float16";
      return true;
    }
    if (consume("u16")) {
      Out.Left = "char16_t";
      return true;
    }
    if (consume("u32")) {
      Out.Left = "char32_t";
      return true;
    }
    if (consume("u8")) {
      Out.Left = "char8_t";
      return true;
    }
    if (consume("Dn")) {
      Out.Left = "nullptr_t";
      return true;
    }
    if (consume("Da")) {
      Out.Left = "auto";
      return true;
    }

    char C = Input[Pos++];
    switch (C) {
    // Builtin types (§5.2)
    case 'v':
      Out.Left = "void";
      return true;
    case 'b':
      Out.Left = "bool";
      return true;
    case 'c':
      Out.Left = "char";
      return true;
    case 'a':
      Out.Left = "signed char";
      return true;
    case 'h':
      Out.Left = "unsigned char";
      return true;
    case 's':
      Out.Left = "short";
      return true;
    case 't':
      Out.Left = "unsigned short";
      return true;
    case 'i':
      Out.Left = "int";
      return true;
    case 'j':
      Out.Left = "unsigned int";
      return true;
    case 'l':
      Out.Left = "long";
      return true;
    case 'm':
      Out.Left = "unsigned long";
      return true;
    case 'x':
      Out.Left = "long long";
      return true;
    case 'y':
      Out.Left = "unsigned long long";
      return true;
    case 'n':
      Out.Left = "__int128";
      return true;
    case 'o':
      Out.Left = "unsigned __int128";
      return true;
    case 'w':
      Out.Left = "wchar_t";
      return true;
    case 'f':
      Out.Left = "float";
      return true;
    case 'd':
      Out.Left = "double";
      return true;
    case 'e':
      Out.Left = "long double";
      return true;

    // Compound types (§5.2)
    case 'P': {
      if (!parseType(Out))
        return false;
      applyDeclaratorOp(Out, "*");
      return checkSize(Out.Left) && checkSize(Out.Right);
    }
    case 'R': {
      if (!parseType(Out))
        return false;
      applyDeclaratorOp(Out, "&");
      return checkSize(Out.Left) && checkSize(Out.Right);
    }
    case 'O': {
      if (!parseType(Out))
        return false;
      applyDeclaratorOp(Out, "&&");
      return checkSize(Out.Left) && checkSize(Out.Right);
    }
    case 'Q': {
      bool IsConst = false;
      bool IsVolatile = false;
      bool IsRestrict = false;

      // Support explicit '_'-delimited qualifier groups (e.g. Qcv_i, Qc_v).
      size_t Scan = 0;
      bool HasUnderscore = false;
      bool SeenC = false, SeenV = false, SeenR = false;
      while (Scan < 3 && Pos + Scan < Input.size()) {
        char Ch = Input[Pos + Scan];
        if (Ch == '_') {
          HasUnderscore = (Scan > 0);
          break;
        }
        if (Ch == 'c' && !SeenC) {
          SeenC = true;
          ++Scan;
        } else if (Ch == 'v' && !SeenV) {
          SeenV = true;
          ++Scan;
        } else if (Ch == 'r' && !SeenR) {
          SeenR = true;
          ++Scan;
        } else {
          break;
        }
      }

      if (HasUnderscore) {
        IsConst = SeenC;
        IsVolatile = SeenV;
        IsRestrict = SeenR;
        Pos += Scan + 1;
      } else {
        if (eof())
          return false;
        char FirstQ = peek();
        if (FirstQ == 'c')
          IsConst = true;
        else if (FirstQ == 'v')
          IsVolatile = true;
        else if (FirstQ == 'r')
          IsRestrict = true;
        else
          return false;
        ++Pos;

        if (GreedyCVQualifiers) {
          while (!eof()) {
            char Ch = peek();
            if (Ch == 'c' && !IsConst && canStartTypeAt(1)) {
              IsConst = true;
              ++Pos;
            } else if (Ch == 'v' && !IsVolatile && canStartTypeAt(1)) {
              IsVolatile = true;
              ++Pos;
            } else if (Ch == 'r' && !IsRestrict) {
              IsRestrict = true;
              ++Pos;
            } else {
              break;
            }
          }
        } else {
          // 'r' cannot start a <type>, so consume unambiguous trailing 'r' or
          // 'vr' even in single-qualifier mode.
          if (!IsVolatile && !IsRestrict && peek(0) == 'v' && peek(1) == 'r') {
            IsVolatile = true;
            IsRestrict = true;
            Pos += 2;
          } else if (!IsRestrict && peek() == 'r') {
            IsRestrict = true;
            ++Pos;
          }
        }
      }

      if (!parseType(Out))
        return false;
      applyQualifiers(Out, IsConst, IsVolatile, IsRestrict);
      return checkSize(Out.Left) && checkSize(Out.Right);
    }
    case 'A': {
      // Array: A <size> _ <elem> (empty size allowed for incomplete T[]).
      std::string SizeStr;
      if (!eof() && isDigit(peek())) {
        if (!parseUnsignedStr(SizeStr))
          return false;
      }
      if (!consume('_'))
        return false;
      if (!parseType(Out))
        return false;
      Out.Right = "[" + SizeStr + "]" + Out.Right;
      return checkSize(Out.Left) && checkSize(Out.Right);
    }
    case 'M': {
      // Member pointer: M <class> <member>
      std::string ClassStr;
      if (peek() == 'C') {
        if (!parseTypeStr(ClassStr))
          return false;
      } else {
        if (!parseTypePath(ClassStr))
          return false;
      }
      if (!parseType(Out))
        return false;
      std::string Op = ClassStr + "::*";
      applyDeclaratorOp(Out, Op);
      return checkSize(Out.Left) && checkSize(Out.Right);
    }
    case 'G': {
      // Function type: G <ret> F <params> E
      SplitType Ret;
      if (!parseType(Ret))
        return false;
      std::string Sig;
      if (!parseFnSig(Sig))
        return false;
      Out.Left = std::move(Ret.Left);
      Out.Right = Sig + Ret.Right;
      return checkSize(Out.Left) && checkSize(Out.Right);
    }
    case 'C': {
      // Class / struct / union / enum type: C <path>
      if (!parseTypePath(Out.Left))
        return false;
      return checkSize(Out.Left);
    }
    default:
      return false;
    }
  }

  // Parse thunk adjustment:
  //   N<signed>              (non-virtual offset)
  //   V<signed>_<signed>     (non-virtual + virtual offset)
  //   <signed>[V<signed>]    (plain non-virtual, optional virtual offset)
  bool parseThunkAdj(ThunkAdj &Adj) {
    if (eof())
      return false;

    if (consume('N')) {
      return parseSignedStr(Adj.NonVirtual);
    }
    if (consume('V')) {
      if (!parseSignedStr(Adj.NonVirtual))
        return false;
      if (!consume('_'))
        return false;
      if (!parseSignedStr(Adj.Virtual))
        return false;
      Adj.HasVirtual = true;
      return true;
    }

    if (!parseSignedStr(Adj.NonVirtual))
      return false;
    if (consume('V')) {
      if (!parseSignedStr(Adj.Virtual))
        return false;
      Adj.HasVirtual = true;
    }
    return true;
  }

  // Parse module name for _NMI <module-name>.
  bool parseModuleName(std::string &Out) {
    if (eof())
      return false;

    if (consume('S')) {
      OpenEGuard EG(OpenEDepth);
      bool First = true;
      while (!eof() && peek() != 'E') {
        size_t PrevPos = Pos;
        bool IsPartition = consume('P');
        std::string Part;
        if (!parseIdentifier(Part))
          return false;
        if (!First)
          Out.push_back(IsPartition ? ':' : '.');
        Out += Part;
        First = false;
        if (Pos == PrevPos || !checkSize(Out))
          return false;
      }
      return !First && consume('E');
    }

    if (!parseIdentifier(Out))
      return false;

    while (!eof()) {
      size_t PrevPos = Pos;
      if (isNonZeroDigit(peek())) {
        std::string Part;
        if (!parseIdentifier(Part))
          return false;
        Out.push_back('.');
        Out += Part;
      } else if ((peek() == '_' || peek() == 'P') && isNonZeroDigit(peek(1))) {
        ++Pos;
        std::string Part;
        if (!parseIdentifier(Part))
          return false;
        Out.push_back(':');
        Out += Part;
      } else {
        break;
      }
      if (Pos == PrevPos || !checkSize(Out))
        return false;
    }
    return checkSize(Out);
  }

  bool parseTypePathOrClassType(std::string &Out) {
    if (consume('C'))
      return parseTypePath(Out);
    return parseTypePath(Out);
  }

  bool parseTopLevel(std::string &Out) {
    if (!consume("_N") || eof())
      return false;

    if (consume("VT")) {
      std::string Type;
      if (!parseTypePathOrClassType(Type))
        return false;
      Out = "vtable for " + Type;
    } else if (consume("VC")) {
      std::string Derived;
      if (!parseTypePathOrClassType(Derived))
        return false;
      if (!consume('_'))
        return false;
      std::string Offset;
      if (!parseSignedStr(Offset))
        return false;
      if (!consume('_'))
        return false;
      std::string Base;
      if (!parseTypePathOrClassType(Base))
        return false;
      Out = "construction vtable for " + Base + "-in-" + Derived;
    } else if (consume("VU")) {
      std::string Type;
      if (!parseTypePathOrClassType(Type))
        return false;
      Out = "VTT for " + Type;
    } else if (consume("TI")) {
      std::string Type;
      if (!parseTypeStr(Type))
        return false;
      Out = "typeinfo for " + Type;
    } else if (consume("TB")) {
      std::string Type;
      if (!parseTypePathOrClassType(Type))
        return false;
      Out = "typeinfo bases for " + Type;
    } else if (consume("TS")) {
      std::string Type;
      if (!parseTypeStr(Type))
        return false;
      Out = "typeinfo name for " + Type;
    } else if (consume("TLI")) {
      std::string Sym;
      if (!parseEntityName(Sym))
        return false;
      Out = "TLS init function for " + Sym;
    } else if (consume("TLW")) {
      std::string Sym;
      if (!parseEntityName(Sym))
        return false;
      Out = "TLS wrapper function for " + Sym;
    } else if (consume("TH")) {
      ThunkAdj ThisAdj;
      if (!parseThunkAdj(ThisAdj))
        return false;
      bool HasRet = false;
      ThunkAdj RetAdj;
      if (consume("_R")) {
        HasRet = true;
        if (!parseThunkAdj(RetAdj))
          return false;
      }
      if (!consume('_'))
        return false;
      consume("_N");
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
    } else if (consume("GV")) {
      std::string Sym;
      if (!parseEntityName(Sym))
        return false;
      Out = "guard variable for " + Sym;
    } else if (consume("DI")) {
      std::string Sym;
      if (!parseEntityName(Sym))
        return false;
      Out = "dynamic initializer for " + Sym;
    } else if (consume("DD")) {
      std::string Sym;
      if (!parseEntityName(Sym))
        return false;
      Out = "dynamic atexit destructor for " + Sym;
    } else if (consume("RT")) {
      std::string Sym;
      if (!parseEntityName(Sym))
        return false;
      if (!consume('_'))
        return false;
      std::string Idx;
      if (!parseUnsignedStr(Idx))
        return false;
      Out = "reference temporary #" + Idx + " for " + Sym;
    } else if (consume("MI")) {
      std::string Mod;
      if (!parseModuleName(Mod))
        return false;
      Out = "initializer for module " + Mod;
    } else {
      if (!parseNormalSymbol(Out))
        return false;
    }

    return eof() && !Out.empty() && checkSize(Out);
  }

public:
  explicit NocturneDemangler(std::string_view Mangled,
                             bool GreedyCV = false)
      : Input(Mangled), GreedyCVQualifiers(GreedyCV) {}

  bool demangle(std::string &Out) { return parseTopLevel(Out); }
};

} // namespace

char *llvm::nocturneDemangle(std::string_view MangledName) {
  if (MangledName.size() < 3 || MangledName[0] != '_' || MangledName[1] != 'N')
    return nullptr;

  std::string Out;
  {
    NocturneDemangler D(MangledName, /*GreedyCV=*/false);
    if (!D.demangle(Out)) {
      Out.clear();
      NocturneDemangler GreedyD(MangledName, /*GreedyCV=*/true);
      if (!GreedyD.demangle(Out))
        return nullptr;
    }
  }

  char *Buf = static_cast<char *>(std::malloc(Out.size() + 1));
  if (!Buf)
    return nullptr;
  std::memcpy(Buf, Out.data(), Out.size());
  Buf[Out.size()] = '\0';
  return Buf;
}
