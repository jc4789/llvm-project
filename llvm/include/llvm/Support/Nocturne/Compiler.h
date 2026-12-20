//===-- llvm/Support/Nocturne/Compiler.h - Nocturne の方言 ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// llvm/Support/Compiler.h のマクロの、Nocturne の方言（tsuki）での形。C からも
// C++ からも読む。方言は ISO C23・C++23 と nocturne:: の属性、nocturne_ の
// builtin で、GNU と MSVC の拡張を持たない（clang/docs/NocturneDialect.md）。
// ISO の属性は宣言の初めに置く。
//
// Nocturne のイメージが外へ出す名前は [[nocturne::export]] を付けた物だけなので、
// 見え方の印は無い。Nocturne には、weak の名前と sanitizer の実行時のライブラリー
// が無い。方言に形の無い物（診断と最適化の手がかりだけの属性）は空にする。
//
// LLVM_PACKED・LLVM_PACKED_START・LLVM_PACKED_END と LLVM_PRETTY_FUNCTION は
// 定義しない：詰める構造体は定義ごとに [[nocturne::packed]] を付け、型の名前は
// <source_location> から取る。使う所が自分の枝を持つ。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_SUPPORT_NOCTURNE_COMPILER_H
#define LLVM_SUPPORT_NOCTURNE_COMPILER_H

#ifdef __cplusplus
#include <utility> // std::unreachable
#endif

#ifdef __cplusplus
#define LLVM_HAS_CPP_ATTRIBUTE(x) __has_cpp_attribute(x)
#else
#define LLVM_HAS_CPP_ATTRIBUTE(x) 0
#endif

#define LLVM_GNUC_PREREQ(maj, min, patch) 0
#define LLVM_MSC_PREREQ(version) 0

#define LLVM_ATTRIBUTE_VISIBILITY_HIDDEN
#define LLVM_ATTRIBUTE_VISIBILITY_DEFAULT
#define LLVM_EXTERNAL_VISIBILITY
#define LLVM_LIBRARY_VISIBILITY
#define LLVM_LIBRARY_VISIBILITY_NAMESPACE
#define LLVM_ALWAYS_EXPORT [[nocturne::export]]

#ifndef LLVM_ABI_GENERATING_ANNOTATIONS
#define LLVM_ABI_NOT_EXPORTED
#define LLVM_ABI
#define LLVM_TEMPLATE_ABI
#define LLVM_EXPORT_TEMPLATE
#define LLVM_ABI_EXPORT
#define LLVM_ABI_FOR_TEST
#endif

#define LLVM_PREFETCH(addr, rw, locality)

#define LLVM_ATTRIBUTE_UNINITIALIZED
// nocturne::keep は、名前を出し、リンカーにも残させる（used と retain）。
#define LLVM_ATTRIBUTE_USED [[nocturne::keep]]
#define LLVM_ATTRIBUTE_RETAIN [[nocturne::keep]]

#define LLVM_DEPRECATED(MSG, FIX) [[deprecated(MSG)]]

// clang-format off
#define LLVM_SUPPRESS_DEPRECATED_DECLARATIONS_PUSH                             \
  _Pragma("nocturne warning(push)")                                            \
  _Pragma("nocturne warning(\"deprecated-declarations\", off)")
#define LLVM_SUPPRESS_DEPRECATED_DECLARATIONS_POP                              \
  _Pragma("nocturne warning(pop)")
// clang-format on

#define LLVM_ATTRIBUTE_REINITIALIZES
#define LLVM_ATTRIBUTE_UNUSED [[maybe_unused]]
#define LLVM_ATTRIBUTE_WEAK

#define LLVM_READNONE
#define LLVM_READONLY
#define LLVM_ATTRIBUTE_MINSIZE

#define LLVM_LIKELY(EXPR) nocturne_likely((bool)(EXPR))
#define LLVM_UNLIKELY(EXPR) nocturne_unlikely((bool)(EXPR))

#define LLVM_ATTRIBUTE_NOINLINE [[nocturne::inline(never)]]
#define LLVM_ATTRIBUTE_ALWAYS_INLINE [[nocturne::inline(always)]] inline
#if defined(NDEBUG)
#define LLVM_ATTRIBUTE_ALWAYS_INLINE_UNLESS_DEBUG LLVM_ATTRIBUTE_ALWAYS_INLINE
#else
#define LLVM_ATTRIBUTE_ALWAYS_INLINE_UNLESS_DEBUG inline
#endif
#define LLVM_ATTRIBUTE_NODEBUG
#define LLVM_ATTRIBUTE_RETURNS_NONNULL
#ifdef __cplusplus
#define LLVM_ATTRIBUTE_RESTRICT
#else
#define LLVM_ATTRIBUTE_RESTRICT restrict
#endif
#define LLVM_ATTRIBUTE_RETURNS_NOALIAS

#define LLVM_FALLTHROUGH [[fallthrough]]

#ifdef __cplusplus
#define LLVM_REQUIRE_CONSTANT_INITIALIZATION constinit
#else
// C のファイルの有効範囲の物の初めの値は、いつも定数の式（C23 の 6.7.11）。
#define LLVM_REQUIRE_CONSTANT_INITIALIZATION
#endif

#define LLVM_GSL_OWNER
#define LLVM_GSL_POINTER
#define LLVM_LIFETIME_BOUND
#define LLVM_CTOR_NODISCARD [[nodiscard]]

#define LLVM_SUPPRESS_MSVC_ATTR_IS_VENDOR_EXT_PUSH
#define LLVM_SUPPRESS_MSVC_ATTR_IS_VENDOR_EXT_POP
#define LLVM_NO_UNIQUE_ADDRESS [[no_unique_address]]

#define LLVM_EXTENSION

#ifdef __cplusplus
#define LLVM_BUILTIN_UNREACHABLE std::unreachable()
#else
#define LLVM_BUILTIN_UNREACHABLE unreachable()
#endif
#define LLVM_BUILTIN_TRAP nocturne_trap()
#define LLVM_BUILTIN_DEBUGTRAP nocturne_break()
#define LLVM_ASSUME_ALIGNED(p, a) (p)

#define LLVM_MEMORY_SANITIZER_BUILD 0
#define __msan_allocated_memory(p, size)
#define __msan_unpoison(p, size)
#define LLVM_NO_SANITIZE_MEMORY_ATTRIBUTE
#define LLVM_ADDRESS_SANITIZER_BUILD 0
#define __asan_poison_memory_region(p, size)
#define __asan_unpoison_memory_region(p, size)
#define LLVM_HWADDRESS_SANITIZER_BUILD 0
#define LLVM_THREAD_SANITIZER_BUILD 0
#define TsanHappensBefore(cv)
#define TsanHappensAfter(cv)
#define TsanIgnoreWritesBegin()
#define TsanIgnoreWritesEnd()
#define LLVM_NO_SANITIZE(KIND)

#if !defined(NDEBUG) || defined(LLVM_ENABLE_DUMP)
#define LLVM_DUMP_METHOD [[nocturne::inline(never)]] [[nocturne::keep]]
#else
#define LLVM_DUMP_METHOD [[nocturne::inline(never)]]
#endif

#if LLVM_ENABLE_THREADS
#define LLVM_THREAD_LOCAL thread_local
#else
#define LLVM_THREAD_LOCAL
#endif

#if defined(__cpp_exceptions)
#define LLVM_ENABLE_EXCEPTIONS 1
#endif

#define LLVM_NO_PROFILE_INSTRUMENT_FUNCTION
#define LLVM_PREFERRED_TYPE(T)
#define LLVM_MOVABLE_POLYMORPHIC_TYPE

#define LLVM_DECLARE_VIRTUAL_ANCHOR_FUNCTION() virtual void anchor()

#endif // LLVM_SUPPORT_NOCTURNE_COMPILER_H
