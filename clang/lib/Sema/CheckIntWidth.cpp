//===- CheckIntWidth.cpp - 32 bit の計算が int の幅へ広がる所 -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// int が 64 bit の対象では、uint32_t は式の中で符号付きの 64 bit に上がる。+、-、*、
// <<、~ の下の 32 bit は int の幅に依らないので、32 bit へ戻して使う限り結果は変わら
// ない。変わるのは、戻す前に上の bit を見る演算（>>、/、%、比較、添字、真偽、浮動小数
// への変換）が来た時だけである。
//
// 式を葉から辿り、値ごとに、int が 32 bit ならどう扱われたか（Model）、64 bit で計算した
// 値の範囲、32 bit で巻き戻ったはずの演算（Excess）を求め、Excess が残る値を上の bit を
// 見る演算が受ける所を警告する。
//
// 記憶の上の形も同じ前提を持つ。幅を言わない int と 32 bit の物とで同じ番地を読み書き
// するポインターの変換、memcpy、union は、別の組（-Wint-width-layout）で警告する。
//
//===----------------------------------------------------------------------===//

#include "CheckIntWidth.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/Support/MathExtras.h"

using namespace clang;

namespace {

constexpr int64_t U32Max = UINT32_MAX;

/// 32 bit で巻き戻ったはずの演算。後の物ほど、巻き戻りを前提に書かれた見込みが高い。
enum class Wrap { None, Sum, Product, Difference, Cast, Shift, Negate, Hash, Not };

/// 幅を言わない int。
bool isPlainInt(QualType T) {
  const auto *B = T->getAs<BuiltinType>();
  return B && (B->getKind() == BuiltinType::Int || B->getKind() == BuiltinType::UInt);
}

/// 記憶の上で、幅を言わない int と 32 bit の物を重ねる方法。警告の文の %select の順。
enum class Layout { Pointer, Copy, Union };

/// 配列を剥いだ要素が、int と大きさの違う数の型か。Bytes は、char も数えるか。
bool isOtherNumber(ASTContext &C, QualType T, bool Bytes) {
  T = C.getBaseElementType(T).getCanonicalType();
  if (T->isDependentType() || T->isIncompleteType() || isPlainInt(T) ||
      !(T->isArithmeticType() || T->isEnumeralType()) || T->isBooleanType())
    return false;
  return C.getTypeSize(T) < C.getTypeSize(C.IntTy) && (Bytes || !T->isCharType());
}

/// 上の bit を見る演算。警告の文の %select の順。
enum class Use { ShiftRight, Divide, Compare, Index, Truth, Floating, Widen };

struct Value {
  /// int が 32 bit の時の型：符号付き、符号なし（巻き戻る）、初めから広い。
  enum Model { Signed, Unsigned, Wide } M = Wide;
  int64_t Min = INT64_MIN, Max = INT64_MAX;
  Wrap W = Wrap::None;
  const Expr *Excess = nullptr;
  /// 葉に、幅が 32 bit と宣言された型がある。無ければ、幅を言わない int だけの式。
  bool Fixed = false;

  bool constant() const { return Min == Max; }
  bool fits() const {
    return M == Unsigned ? Min >= 0 && Max <= U32Max
                         : Min >= INT32_MIN && Max <= INT32_MAX;
  }
  void excess(Wrap By, const Expr *E) {
    if (By > W) {
      W = By;
      Excess = E;
    }
  }
  void settle() {
    W = Wrap::None;
    Excess = nullptr;
  }
  /// int が 32 bit の時の型の範囲に収める。
  void clamp() {
    if (M == Wide || fits())
      return;
    Min = M == Unsigned ? 0 : INT32_MIN;
    Max = M == Unsigned ? U32Max : INT32_MAX;
  }
};

int64_t add(int64_t A, int64_t B) {
  int64_t R;
  return llvm::AddOverflow(A, B, R) ? (B < 0 ? INT64_MIN : INT64_MAX) : R;
}
int64_t sub(int64_t A, int64_t B) {
  int64_t R;
  return llvm::SubOverflow(A, B, R) ? (B > 0 ? INT64_MIN : INT64_MAX) : R;
}
int64_t mul(int64_t A, int64_t B) {
  int64_t R;
  return llvm::MulOverflow(A, B, R) ? ((A < 0) != (B < 0) ? INT64_MIN : INT64_MAX)
                                    : R;
}

class Checker {
  Sema &S;
  ASTContext &C;
  /// 回転 X << a | Y >> (32 - a) の、右へずらす側。
  llvm::SmallPtrSet<const Expr *, 4> Rotations;
  /// 結果のうち、元の 32 bit に入っていた bit だけが使われる右シフト。
  llvm::SmallPtrSet<const Expr *, 4> Masked;

public:
  explicit Checker(Sema &S) : S(S), C(S.Context) {}

  void checkFull(const Expr *E) { widen(eval(E)); }

private:
  Value eval(const Expr *E);
  Value ofType(QualType T) const;
  Value leaf(const Expr *E) const;
  Value evalCast(const CastExpr *E);
  Value evalBinary(const BinaryOperator *E);
  Value evalUnary(const UnaryOperator *E);
  Value combine(const Expr *E, BinaryOperatorKind Op, Value L, Value R);
  void shiftRight(const BinaryOperator *E, const Value &L, const Value &R);
  void compare(const BinaryOperator *E, const Value &X, const Expr *Other,
               const Value &Y);
  void findRotation(const BinaryOperator *E);
  void findMasked(const Expr *E, unsigned Bits);

  void pun(const CastExpr *E);
  void copy(const CallExpr *E);

  void report(const Value &V, Use U, bool Likely);
  void truth(const Value &V) {
    report(V, Use::Truth, V.W == Wrap::Shift || V.W == Wrap::Not);
  }
  void index(const Value &V) {
    if (V.W >= Wrap::Hash)
      report(V, Use::Index, /*Likely=*/true);
  }
  /// 幅を言わない変数、引数、結果、または広い型へ渡る値。
  void widen(const Value &V) {
    if (V.W >= Wrap::Shift)
      report(V, Use::Widen, /*Likely=*/false);
  }
};

void Checker::report(const Value &V, Use U, bool Likely) {
  if (V.W == Wrap::None)
    return;
  unsigned ID = !Likely   ? diag::warn_int_width_widen
                : V.Fixed ? diag::warn_int_width_wrap
                          : diag::warn_int_width_wrap_plain;
  S.Diag(V.Excess->getExprLoc(), ID)
      << static_cast<unsigned>(C.getIntWidth(C.IntTy)) << static_cast<unsigned>(U)
      << V.Excess->getSourceRange();
}

/// 型 T の、中身の分からない値。
Value Checker::ofType(QualType T) const {
  Value V;
  T = T.getCanonicalType().getUnqualifiedType();
  if (const auto *A = T->getAs<AtomicType>())
    T = A->getValueType().getCanonicalType().getUnqualifiedType();
  if (!T->isIntegralOrEnumerationType() || T->isBitIntType())
    return V;
  if (const auto *ED = T->getAsEnumDecl()) {
    if (!ED->isComplete())
      return V;
    T = ED->getIntegerType().getCanonicalType();
    if (C.getIntWidth(T) > 32 && !isPlainInt(T))
      return V;
    V.M = Value::Signed;
    V.clamp();
    if (ED->getNumNegativeBits() == 0)
      V.Min = 0;
    return V;
  }
  unsigned Width = C.getIntWidth(T);
  bool Plain = isPlainInt(T);
  if (Width > 32 && !Plain)
    return V;
  bool IsUnsigned = T->isUnsignedIntegerType();
  if (Plain || Width == 32) {
    V.M = IsUnsigned ? Value::Unsigned : Value::Signed;
    V.Fixed = !Plain;
    V.clamp();
    return V;
  }
  V.M = Value::Signed;
  V.Min = IsUnsigned ? 0 : llvm::minIntN(Width);
  V.Max = IsUnsigned ? static_cast<int64_t>(llvm::maxUIntN(Width))
                     : llvm::maxIntN(Width);
  return V;
}

/// int * と、大きさの違う数のポインターとの間の変換。
void Checker::pun(const CastExpr *E) {
  QualType To = E->getType()->getPointeeType(),
           From = E->getSubExpr()->getType()->getPointeeType();
  if (To.isNull() || From.isNull())
    return;
  To = C.getBaseElementType(To);
  From = C.getBaseElementType(From);
  // int を byte の並びとして読むのは、大きさに依らない。
  if (isPlainInt(To) ? isOtherNumber(C, From, /*Bytes=*/true)
                     : isPlainInt(From) && isOtherNumber(C, To, /*Bytes=*/false))
    S.Diag(E->getExprLoc(), From->isAnyCharacterType()
                                ? diag::warn_int_width_layout_loose
                                : diag::warn_int_width_layout)
        << static_cast<unsigned>(C.getIntWidth(C.IntTy))
        << static_cast<unsigned>(Layout::Pointer) << E->getSourceRange();
}

/// int 一つとの間の、int の大きさに足りない memcpy。
void Checker::copy(const CallExpr *E) {
  const FunctionDecl *Callee = E->getDirectCallee();
  if (!Callee || E->getNumArgs() != 3)
    return;
  unsigned ID = Callee->getMemoryFunctionKind();
  if (ID != Builtin::BImemcpy && ID != Builtin::BImemmove)
    return;
  Expr::EvalResult Size;
  if (E->getArg(2)->isValueDependent() || !E->getArg(2)->EvaluateAsInt(Size, C) ||
      Size.Val.getInt().getZExtValue() >= C.getTypeSizeInChars(C.IntTy).getQuantity())
    return;
  for (unsigned I : {0, 1}) {
    const auto *Address = dyn_cast<UnaryOperator>(E->getArg(I)->IgnoreParenCasts());
    if (Address && Address->getOpcode() == UO_AddrOf &&
        isPlainInt(Address->getSubExpr()->getType()))
      S.Diag(Address->getExprLoc(), diag::warn_int_width_layout)
          << static_cast<unsigned>(C.getIntWidth(C.IntTy))
          << static_cast<unsigned>(Layout::Copy) << E->getSourceRange();
  }
}

Value Checker::evalCast(const CastExpr *E) {
  if (E->getCastKind() == CK_BitCast && isa<ExplicitCastExpr>(E))
    pun(E);
  if (E->getCastKind() == CK_IntegralCast)
    findMasked(E->getSubExpr(), C.getIntWidth(E->getType()));
  Value Sub = eval(E->getSubExpr());
  switch (E->getCastKind()) {
  case CK_NoOp:
  case CK_LValueToRValue:
  case CK_AtomicToNonAtomic:
  case CK_NonAtomicToAtomic:
    return Sub;
  case CK_IntegralToBoolean:
    truth(Sub);
    return ofType(E->getType());
  case CK_IntegralToFloating:
    report(Sub, Use::Floating, Sub.W >= Wrap::Shift);
    return Value();
  case CK_IntegralCast:
    break;
  default:
    return ofType(E->getType());
  }

  QualType T = E->getType();
  bool Implicit = isa<ImplicitCastExpr>(E);
  // int への昇格と、unsigned との通常の算術変換は、葉の宣言の幅を変えない。
  if (Implicit && isPlainInt(T) && Sub.M != Value::Wide) {
    if (T->isUnsignedIntegerType() && Sub.M == Value::Signed) {
      Sub.M = Value::Unsigned;
      if (Sub.constant() && Sub.Min < 0)
        Sub.Min = Sub.Max = static_cast<uint32_t>(Sub.Min);
    }
    return Sub;
  }

  Value V = ofType(T);
  if (V.M == Value::Wide) {
    if (Sub.W != Wrap::Shift)
      widen(Sub);
    return V;
  }
  if (Sub.M != Value::Wide && !Sub.Excess && Sub.Min >= V.Min && Sub.Max <= V.Max) {
    V.Min = Sub.Min;
    V.Max = Sub.Max;
    return V;
  }
  // 32 bit 以下の型への変換は、上の bit を落とす。幅を言わない型への変換は落とさない。
  if (isPlainInt(T) && Sub.M != Value::Wide) {
    V.Fixed = Sub.Fixed;
    if (Sub.Excess)
      V.excess(Sub.W, Sub.Excess);
    else if (V.M == Value::Unsigned && Sub.Min < 0 && !Sub.constant())
      V.excess(Wrap::Cast, E);
  }
  return V;
}

Value Checker::evalUnary(const UnaryOperator *E) {
  Value V = eval(E->getSubExpr());
  switch (E->getOpcode()) {
  case UO_Plus:
  case UO_Extension:
    return V;
  case UO_LNot:
    // C では、int の値がそのまま真偽に使われる。
    truth(V);
    return ofType(C.BoolTy);
  case UO_Minus:
  case UO_Not: {
    if (V.M == Value::Wide)
      return V;
    bool Not = E->getOpcode() == UO_Not;
    int64_t Min = sub(Not ? -1 : 0, V.Max), Max = sub(Not ? -1 : 0, V.Min);
    V.Min = Min;
    V.Max = Max;
    if (V.M == Value::Unsigned && V.constant()) {
      V.Min = V.Max = static_cast<uint32_t>(V.Min);
      return V;
    }
    if (V.M == Value::Unsigned && !V.fits())
      V.excess(Not ? Wrap::Not : Wrap::Negate, E);
    return V;
  }
  default:
    return leaf(E);
  }
}

Value Checker::combine(const Expr *E, BinaryOperatorKind Op, Value L, Value R) {
  Value V;
  bool Shift = Op == BO_Shl || Op == BO_Shr;
  if (L.M == Value::Wide || (!Shift && R.M == Value::Wide))
    return V;
  V.M = !Shift && R.M == Value::Unsigned ? Value::Unsigned : L.M;
  V.Fixed = L.Fixed || (!Shift && R.Fixed);

  // 下の 32 bit だけを次へ渡す演算：Excess は残る。
  auto carry = [&] {
    if (L.Excess)
      V.excess(L.W, L.Excess);
    if (R.Excess)
      V.excess(R.W, R.Excess);
  };
  auto computed = [&](Wrap W) {
    if (V.constant() && !L.Excess && !R.Excess) {
      if (V.M == Value::Unsigned)
        V.Min = V.Max = static_cast<uint32_t>(V.Min);
      return;
    }
    carry();
    if (V.M == Value::Unsigned && !V.fits())
      V.excess(W, E);
    else if (V.M == Value::Signed)
      V.clamp(); // 32 bit の符号付きの溢れは、巻き戻りの約束が無い。
  };

  switch (Op) {
  case BO_Add:
    V.Min = add(L.Min, R.Min);
    V.Max = add(L.Max, R.Max);
    computed(Wrap::Sum);
    return V;
  case BO_Sub:
    V.Min = sub(L.Min, R.Max);
    V.Max = sub(L.Max, R.Min);
    computed(Wrap::Difference);
    return V;
  case BO_Mul: {
    int64_t P[] = {mul(L.Min, R.Min), mul(L.Min, R.Max), mul(L.Max, R.Min),
                   mul(L.Max, R.Max)};
    V.Min = *llvm::min_element(P);
    V.Max = *llvm::max_element(P);
    // 2^32 を法として逆元を持つ大きな定数を掛けるのは、混ぜるためである。
    auto mixes = [](const Value &K) {
      return K.constant() && (K.Min & 1) && K.Min >= (1 << 24);
    };
    computed(mixes(L) || mixes(R) ? Wrap::Hash : Wrap::Product);
    return V;
  }
  case BO_Shl: {
    int64_t Amount = std::clamp<int64_t>(R.Max, 0, 31);
    V.Min = mul(std::min<int64_t>(L.Min, 0), int64_t(1) << Amount);
    V.Max = mul(std::max<int64_t>(L.Max, 0), int64_t(1) << Amount);
    if (L.constant() && R.constant()) {
      V.Min = V.Max = mul(L.Min, int64_t(1) << Amount);
      V.M = V.Max > INT32_MAX ? Value::Unsigned : V.M;
      return V;
    }
    // 定数をずらすのは、その幅の中の bit を選ぶため。
    if (L.constant() && !L.Excess) {
      V.Min = L.Min;
      V.Max = INT64_MAX;
      if (L.Min >= 0) {
        V.Max = V.M == Value::Unsigned ? U32Max : INT32_MAX;
      } else {
        V.Min = INT32_MIN;
        V.Max = L.Min;
      }
      return V;
    }
    if (L.Excess)
      V.excess(L.W, L.Excess);
    if (!V.fits())
      V.excess(Wrap::Shift, E);
    return V;
  }
  case BO_And:
    carry();
    if (L.Min >= 0 || R.Min >= 0) {
      V.Min = 0;
      V.Max = std::min(L.Min >= 0 ? L.Max : INT64_MAX,
                       R.Min >= 0 ? R.Max : INT64_MAX);
    }
    if (V.Min >= 0 && V.Max <= U32Max)
      V.settle();
    return V;
  case BO_Or:
  case BO_Xor:
    carry();
    if (L.Min >= 0 && R.Min >= 0) {
      V.Min = 0;
      uint64_t Top = static_cast<uint64_t>(std::max(L.Max, R.Max));
      V.Max = static_cast<int64_t>(llvm::maskTrailingOnes<uint64_t>(
          std::min(63u, static_cast<unsigned>(llvm::bit_width(Top)))));
    } else {
      V.Min = std::min(L.Min, R.Min);
      V.Max = std::max(L.Max, R.Max);
    }
    if (!V.Excess)
      V.clamp();
    return V;
  case BO_Shr: {
    int64_t Least = std::clamp<int64_t>(R.Min, 0, 63);
    V.Min = L.Min < 0 ? L.Min >> Least : 0;
    V.Max = std::max<int64_t>(L.Max, 0) >> Least;
    V.clamp();
    return V;
  }
  case BO_Div:
  case BO_Rem:
    V.clamp();
    return V;
  default:
    return Value();
  }
}

void Checker::findRotation(const BinaryOperator *E) {
  auto Shift = [](const Expr *X) -> const BinaryOperator * {
    const auto *B = dyn_cast<BinaryOperator>(X->IgnoreParenImpCasts());
    return B && B->isShiftOp() ? B : nullptr;
  };
  const BinaryOperator *L = Shift(E->getLHS()), *R = Shift(E->getRHS());
  if (!L || !R || L->getOpcode() == R->getOpcode())
    return;
  std::optional<llvm::APSInt> A = L->getRHS()->getIntegerConstantExpr(C),
                              B = R->getRHS()->getIntegerConstantExpr(C);
  if (A && B && A->getExtValue() + B->getExtValue() == 32)
    Rotations.insert(L->getOpcode() == BO_Shr ? L : R);
}

/// E が定数だけの右シフトで、使われるのが結果の下の Bits bit だけの時。
void Checker::findMasked(const Expr *E, unsigned Bits) {
  const auto *Down = dyn_cast<BinaryOperator>(E->IgnoreParenImpCasts());
  if (!Down || Down->getOpcode() != BO_Shr || Down->getRHS()->isValueDependent())
    return;
  std::optional<llvm::APSInt> Amount = Down->getRHS()->getIntegerConstantExpr(C);
  if (Amount && Amount->getExtValue() >= 0 && Amount->getExtValue() + Bits <= 32)
    Masked.insert(Down);
}

void Checker::shiftRight(const BinaryOperator *E, const Value &L,
                         const Value &R) {
  if (Masked.contains(E))
    return;
  // x >> (32 - n) は、32 bit の一番上の n bit を取る。
  const auto *Amount = dyn_cast<BinaryOperator>(E->getRHS()->IgnoreParenImpCasts());
  bool Top = Rotations.contains(E);
  if (!Top && Amount && Amount->getOpcode() == BO_Sub) {
    std::optional<llvm::APSInt> Width =
        Amount->getLHS()->getIntegerConstantExpr(C);
    Top = Width && *Width == 32;
  }
  bool Likely = Top || L.W >= Wrap::Shift;
  if (L.W == Wrap::Cast)
    Likely |= R.constant() && R.Min >= 8;
  else if (L.W == Wrap::Difference)
    Likely |= R.constant() && R.Min >= 16;
  report(L, Use::ShiftRight, Likely);
}

/// 比較 E の片側 X。Other と Y はもう片側。
void Checker::compare(const BinaryOperator *E, const Value &X, const Expr *Other,
                      const Value &Y) {
  Other = Other->IgnoreParenImpCasts();
  bool Equality = E->isEqualityOp();
  switch (X.W) {
  case Wrap::None: {
    // 32 bit では -1 と 0xFFFFFFFF が等しい。
    if (Equality && X.M == Value::Unsigned && X.Fixed &&
        Y.M == Value::Signed && Y.Min < 0 && !Y.constant() && !Y.Excess) {
      Value V = Y;
      V.Fixed = true;
      V.excess(Wrap::Cast, Other);
      report(V, Use::Compare, /*Likely=*/false);
    }
    return;
  }
  case Wrap::Sum: {
    // 溢れの検査 a + b < a。
    const auto *Add = dyn_cast<BinaryOperator>(X.Excess);
    if (X.Fixed && Add && Add->getOpcode() == BO_Add &&
        (Expr::isSameComparisonOperand(Add->getLHS()->IgnoreParenImpCasts(), Other) ||
         Expr::isSameComparisonOperand(Add->getRHS()->IgnoreParenImpCasts(), Other)))
      report(X, Use::Compare, /*Likely=*/true);
    return;
  }
  case Wrap::Product:
    return;
  case Wrap::Difference:
    // 32 bit の符号なしの差は負にならず、x - '0' < 10 は範囲の検査になる。int が
    // 広いと符号付きで比べ、負の差が検査を通る。
    if (!Equality && E->getLHS()->getType()->isSignedIntegerType()) {
      const auto *Sub = dyn_cast<BinaryOperator>(X.Excess);
      std::optional<llvm::APSInt> Low;
      if (Sub && Sub->getOpcode() == BO_Sub)
        Low = Sub->getRHS()->getIntegerConstantExpr(C);
      report(X, Use::Compare, Low && *Low > 1);
    }
    else if (Equality && !(Y.constant() && Y.Min == 0))
      report(X, Use::Compare, /*Likely=*/false);
    return;
  case Wrap::Cast:
    if (Equality)
      report(X, Use::Compare, /*Likely=*/false);
    return;
  case Wrap::Shift:
  case Wrap::Negate:
  case Wrap::Hash:
  case Wrap::Not:
    // 幅を言わない型だけの比較は、どちらも int の幅で計算するので食い違わない。
    report(X, Use::Compare,
           Y.M != Value::Wide && X.M == Value::Unsigned && (X.Fixed || Y.Fixed));
    return;
  }
}

Value Checker::evalBinary(const BinaryOperator *E) {
  BinaryOperatorKind Op = E->getOpcode();
  if (Op == BO_Or || Op == BO_Xor || Op == BO_Add)
    findRotation(E);
  if (Op == BO_And) {
    const Expr *Side[] = {E->getLHS(), E->getRHS()};
    for (unsigned I : {0, 1})
      if (std::optional<llvm::APSInt> Mask = Side[I]->getIntegerConstantExpr(C);
          Mask && !Mask->isNegative())
        findMasked(Side[1 - I], Mask->getActiveBits());
  }
  Value L = eval(E->getLHS()), R = eval(E->getRHS());
  if (Op == BO_Comma)
    return R;
  if (Op == BO_Assign) {
    widen(R);
    return leaf(E->getLHS());
  }
  if (E->isLogicalOp()) {
    truth(L);
    truth(R);
    return ofType(C.BoolTy);
  }
  if (E->isComparisonOp()) {
    if (E->getLHS()->getType()->isIntegralOrEnumerationType() &&
        E->getRHS()->getType()->isIntegralOrEnumerationType()) {
      compare(E, L, E->getRHS(), R);
      compare(E, R, E->getLHS(), L);
    }
    return ofType(C.BoolTy);
  }

  bool Assigns = E->isCompoundAssignmentOp();
  if (Assigns)
    Op = BinaryOperator::getOpForCompoundAssignment(Op);
  if (E->getType()->isPointerType()) {
    index(L);
    index(R);
    return Value();
  }
  if (!E->getType()->isIntegralOrEnumerationType())
    return Value();
  if (Op == BO_Shr) {
    shiftRight(E, L, R);
  } else if (Op == BO_Div || Op == BO_Rem) {
    report(L, Use::Divide, L.W >= Wrap::Negate);
    report(R, Use::Divide, R.W >= Wrap::Negate);
  }
  Value V = combine(E, Op, L, R);
  if (!Assigns)
    return V;
  if (isPlainInt(E->getLHS()->getType()))
    widen(V);
  return leaf(E->getLHS());
}

Value Checker::leaf(const Expr *E) const {
  // 依存する型の初期化の括弧の並び（ParenListExpr）は、型を持たない。
  if (E->getType().isNull())
    return Value();
  if (const FieldDecl *Field = E->getSourceBitField())
    if (unsigned Width = Field->getBitWidthValue(); Width && Width < 32) {
      bool IsUnsigned = Field->getType()->isUnsignedIntegerOrEnumerationType();
      Value V;
      V.M = Value::Signed;
      V.Min = IsUnsigned ? 0 : llvm::minIntN(Width);
      V.Max = IsUnsigned ? static_cast<int64_t>(llvm::maxUIntN(Width))
                         : llvm::maxIntN(Width);
      return V;
    }
  return ofType(E->getType());
}

Value Checker::eval(const Expr *E) {
  E = E->IgnoreParens();
  // テンプレートの定義の中の依存する部分は、実体化した時に調べる。
  if (E->isTypeDependent() || E->isValueDependent())
    return Value();
  if (const auto *F = dyn_cast<FullExpr>(E))
    return eval(F->getSubExpr());
  if (const auto *M = dyn_cast<MaterializeTemporaryExpr>(E))
    return eval(M->getSubExpr());
  if (const auto *N = dyn_cast<SubstNonTypeTemplateParmExpr>(E))
    return eval(N->getReplacement());
  if (const auto *Cast = dyn_cast<CastExpr>(E))
    return evalCast(Cast);
  if (const auto *B = dyn_cast<BinaryOperator>(E))
    return evalBinary(B);
  if (const auto *U = dyn_cast<UnaryOperator>(E))
    return evalUnary(U);

  if (const auto *Choice = dyn_cast<ConditionalOperator>(E)) {
    truth(eval(Choice->getCond()));
    Value L = eval(Choice->getTrueExpr()), R = eval(Choice->getFalseExpr());
    if (L.M == Value::Wide || R.M == Value::Wide)
      return Value();
    Value V = L;
    if (R.M == Value::Unsigned)
      V.M = Value::Unsigned;
    V.Min = std::min(L.Min, R.Min);
    V.Max = std::max(L.Max, R.Max);
    V.Fixed |= R.Fixed;
    if (R.Excess)
      V.excess(R.W, R.Excess);
    return V;
  }

  if (const auto *Subscript = dyn_cast<ArraySubscriptExpr>(E)) {
    eval(Subscript->getBase());
    index(eval(Subscript->getIdx()));
    return leaf(E);
  }

  if (const auto *Call = dyn_cast<CallExpr>(E)) {
    eval(Call->getCallee());
    copy(Call);
    for (const Expr *Arg : Call->arguments())
      widen(eval(Arg));
    return leaf(E);
  }

  // 定数。接尾辞の無い 10 進や 16 進の定数は、値が入る 32 bit の型の物として読む。
  const auto *Ref = dyn_cast<DeclRefExpr>(E);
  if (isa<IntegerLiteral, CharacterLiteral>(E) ||
      (Ref && (isa<EnumConstantDecl>(Ref->getDecl()) ||
               Ref->getType().isConstQualified()))) {
    Value V = leaf(E);
    Expr::EvalResult Result;
    if (V.M == Value::Wide || !E->EvaluateAsInt(Result, C))
      return V;
    const llvm::APSInt &N = Result.Val.getInt();
    if (!N.isRepresentableByInt64() || N.getExtValue() < INT32_MIN ||
        N.getExtValue() > U32Max)
      return Value();
    V.Min = V.Max = N.getExtValue();
    if (V.Max > INT32_MAX)
      V.M = Value::Unsigned;
    // 定数は、どちらの幅の式にも現れる。
    V.Fixed = false;
    return V;
  }

  // 評価しない式と、文として別に調べた式の中へは入らない。
  if (isa<UnaryExprOrTypeTraitExpr, StmtExpr, LambdaExpr, BlockExpr,
          OpaqueValueExpr, CXXNoexceptExpr, CXXTypeidExpr, RequiresExpr>(E))
    return leaf(E);
  if (const auto *List = dyn_cast<InitListExpr>(E)) {
    if (const InitListExpr *Semantic = List->getSemanticForm())
      List = Semantic;
    for (const Expr *Init : List->inits())
      if (Init)
        widen(eval(Init));
    return leaf(E);
  }
  for (const Stmt *Child : E->children())
    if (const auto *Sub = dyn_cast_or_null<Expr>(Child))
      eval(Sub);
  return leaf(E);
}

} // namespace

void sema::checkIntWidth(Sema &S, const Expr *E) {
  if (S.Context.getIntWidth(S.Context.IntTy) <= 32 || E->containsErrors())
    return;
  SourceLocation Loc = E->getExprLoc();
  if (S.Diags.isIgnored(diag::warn_int_width_wrap, Loc) &&
      S.Diags.isIgnored(diag::warn_int_width_wrap_plain, Loc) &&
      S.Diags.isIgnored(diag::warn_int_width_widen, Loc) &&
      S.Diags.isIgnored(diag::warn_int_width_layout, Loc) &&
      S.Diags.isIgnored(diag::warn_int_width_layout_loose, Loc))
    return;
  Checker(S).checkFull(E);
}

void sema::checkIntWidth(Sema &S, const RecordDecl *Union) {
  ASTContext &C = S.Context;
  if (C.getIntWidth(C.IntTy) <= 32 || Union->isInvalidDecl() ||
      Union->isDependentContext() ||
      S.Diags.isIgnored(diag::warn_int_width_layout_loose, Union->getLocation()))
    return;
  if (llvm::none_of(Union->fields(), [&](const FieldDecl *F) {
        return !F->isBitField() && isOtherNumber(C, F->getType(), /*Bytes=*/false);
      }))
    return;
  for (const FieldDecl *F : Union->fields())
    if (!F->isBitField() && isPlainInt(C.getBaseElementType(F->getType())))
      S.Diag(F->getLocation(), diag::warn_int_width_layout_loose)
          << static_cast<unsigned>(C.getIntWidth(C.IntTy))
          << static_cast<unsigned>(Layout::Union) << F->getSourceRange();
}
