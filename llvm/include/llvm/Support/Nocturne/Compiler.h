//===-- llvm/Support/Nocturne/Compiler.h - Nocturne の tsuki --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// llvm/Support/Compiler.h のマクロの、Nocturne の tsuki での形。C からも C++
// からも読む。属性は [[ ]] の標準・tsuki・nocturne の綴り、コンパイラーの演算は
// <tsuki/*.h> と規格の名前で書く。[[ ]] の属性は宣言の初めに置く。
//
// Nocturne のイメージが外へ出す名前は [[nocturne::export]] を付けた物だけなので、
// 見え方の印は無い。Nocturne には、weak の名前と sanitizer の実行時のライブラリー
// が無い。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_SUPPORT_NOCTURNE_COMPILER_H
#define LLVM_SUPPORT_NOCTURNE_COMPILER_H

#include <tsuki/frame.h>
#include <tsuki/hint.h>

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

#define LLVM_PREFETCH(addr, rw, locality) tsuki_prefetch(addr, rw, locality)

#define LLVM_ATTRIBUTE_UNINITIALIZED [[tsuki::uninitialized]]
// nocturne::keep は、名前を出し、リンカーにも残させる（used と retain）。
#define LLVM_ATTRIBUTE_USED [[nocturne::keep]]
#define LLVM_ATTRIBUTE_RETAIN [[nocturne::keep]]

#define LLVM_DEPRECATED(MSG, FIX) [[tsuki::deprecated(MSG, FIX)]]

// tsuki-format off
#define LLVM_SUPPRESS_DEPRECATED_DECLARATIONS_PUSH                             \
  _Pragma("tsuki diagnostic push")                                             \
  _Pragma("tsuki diagnostic ignored \"-Wdeprecated-declarations\"")
#define LLVM_SUPPRESS_DEPRECATED_DECLARATIONS_POP                              \
  _Pragma("tsuki diagnostic pop")
// tsuki-format on

#define LLVM_ATTRIBUTE_REINITIALIZES [[tsuki::reinitializes]]
#define LLVM_ATTRIBUTE_UNUSED [[maybe_unused]]
#define LLVM_ATTRIBUTE_WEAK

#define LLVM_READNONE [[tsuki::const]]
#define LLVM_READONLY [[tsuki::pure]]
#define LLVM_ATTRIBUTE_MINSIZE [[tsuki::minsize]]

#define LLVM_LIKELY(EXPR) tsuki_likely(EXPR)
#define LLVM_UNLIKELY(EXPR) tsuki_unlikely(EXPR)

#define LLVM_ATTRIBUTE_NOINLINE [[tsuki::noinline]]
#define LLVM_ATTRIBUTE_ALWAYS_INLINE [[tsuki::always_inline]] inline
#if defined(NDEBUG)
#define LLVM_ATTRIBUTE_ALWAYS_INLINE_UNLESS_DEBUG LLVM_ATTRIBUTE_ALWAYS_INLINE
#else
#define LLVM_ATTRIBUTE_ALWAYS_INLINE_UNLESS_DEBUG inline
#endif
#define LLVM_ATTRIBUTE_NODEBUG [[tsuki::nodebug]]
#define LLVM_ATTRIBUTE_RETURNS_NONNULL [[tsuki::returns_nonnull]]
#ifdef __cplusplus
#define LLVM_ATTRIBUTE_RESTRICT tsuki_restrict
#else
#define LLVM_ATTRIBUTE_RESTRICT restrict
#endif
#define LLVM_ATTRIBUTE_RETURNS_NOALIAS [[tsuki::malloc]]

#define LLVM_FALLTHROUGH [[fallthrough]]

#ifdef __cplusplus
#define LLVM_REQUIRE_CONSTANT_INITIALIZATION constinit
#else
// C のファイルの有効範囲の物の初めの値は、いつも定数の式（C23 の 6.7.11）。
#define LLVM_REQUIRE_CONSTANT_INITIALIZATION
#endif

#define LLVM_GSL_OWNER [[gsl::Owner]]
#define LLVM_GSL_POINTER [[gsl::Pointer]]
#define LLVM_LIFETIME_BOUND [[tsuki::lifetimebound]]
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
#define LLVM_BUILTIN_TRAP tsuki_trap()
#define LLVM_BUILTIN_DEBUGTRAP tsuki_debug_trap()
#define LLVM_ASSUME_ALIGNED(p, a) tsuki_assume_aligned(p, a)

#define LLVM_PACKED(d) _Pragma("pack(push, 1)") d _Pragma("pack(pop)")
#define LLVM_PACKED_START _Pragma("pack(push, 1)")
#define LLVM_PACKED_END _Pragma("pack(pop)")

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
#define LLVM_NO_SANITIZE(KIND) [[tsuki::no_sanitize(KIND)]]

#if !defined(NDEBUG) || defined(LLVM_ENABLE_DUMP)
#define LLVM_DUMP_METHOD [[tsuki::noinline]] [[nocturne::keep]]
#else
#define LLVM_DUMP_METHOD [[tsuki::noinline]]
#endif

#define LLVM_PRETTY_FUNCTION tsuki_function_signature

#if LLVM_ENABLE_THREADS
#define LLVM_THREAD_LOCAL thread_local
#else
#define LLVM_THREAD_LOCAL
#endif

#if defined(__cpp_exceptions)
#define LLVM_ENABLE_EXCEPTIONS 1
#endif

#define LLVM_NO_PROFILE_INSTRUMENT_FUNCTION                                    \
  [[tsuki::no_profile_instrument_function]]
#define LLVM_PREFERRED_TYPE(T) [[tsuki::preferred_type(T)]]
#define LLVM_MOVABLE_POLYMORPHIC_TYPE

// tsuki-format off
#define LLVM_DECLARE_VIRTUAL_ANCHOR_FUNCTION()                                 \
  _Pragma("tsuki diagnostic push")                                             \
  _Pragma("tsuki diagnostic ignored \"-Wunnecessary-virtual-specifier\"")      \
  virtual void anchor()                                                        \
  _Pragma("tsuki diagnostic pop")
// tsuki-format on

#endif // LLVM_SUPPORT_NOCTURNE_COMPILER_H
