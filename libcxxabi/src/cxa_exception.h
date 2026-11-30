//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//
//  C++ の例外の頭と、スレッドごとの例外の状態（docs/nocturne-native-abi.md の §0）。
//
//===----------------------------------------------------------------------===//

#ifndef _CXA_EXCEPTION_H
#define _CXA_EXCEPTION_H

#include <exception> // for std::unexpected_handler and std::terminate_handler
#include <stddef.h>
#include <stdint.h>
#include <nocturne/core/unwind.h> // struct n_unwind_exception、n_unwind_raise（docs/nocturne-native-abi.md の §0）
#include "cxxabi.h"

namespace __cxxabiv1 {

// 例外の頭 struct n_unwind_exception の language の値：ASCII "C++" の 8 byte（残りは 0）の 64 bit の値（§0）。
// 主の例外と従属の例外（std::exception_ptr の再投げ）のどちらも、この印を持つ。違いは __cxa_exception の kind。
static const uint64_t kOurExceptionLanguage = 0x2B2B43;
static const uint64_t kPrimaryException = 0;
static const uint64_t kDependentException = 1;

// 自分の（C++ のランタイムの）例外か。これが偽の例外は、別のランタイム（Rust など）の物で、頭より前を読まない。
_LIBCXXABI_HIDDEN bool __isOurExceptionClass(const n_unwind_exception*);
// 自分の例外が従属の例外か。自分の例外にだけ使う。
_LIBCXXABI_HIDDEN bool __isDependentException(const n_unwind_exception*);

// 例外の頭。投げた物の直前に置く（__cxa_allocate_exception が確保する）。unwindHeader の直後が、投げた物である。
// 投げた物は alignof(max_align_t) に揃うので、頭の大きさもそれの倍数にする。欄は全部 64 bit。
struct alignas(max_align_t) _LIBCXXABI_HIDDEN __cxa_exception {
    uint64_t reserved;      // 頭の大きさを揃えるための 0（上の説明）
    // std::exception_ptr の参照の数
    size_t referenceCount;

    //  投げた物の管理
    std::type_info *exceptionType;
    void (_LIBCXXABI_DTOR_FUNC *exceptionDestructor)(void *);
    std::unexpected_handler unexpectedHandler;
    std::terminate_handler terminateHandler;

    __cxa_exception *nextException;

    // 捕まえている入れ子の数。再投げの間は負（__cxa_rethrow が符号を反転する）
    int64_t handlerCount;

    // __cxx_unwind_handler が、捕まえる型に当てはまった時に書く、捕まえる側に渡す物の番地
    void *adjustedPtr;

    // kPrimaryException か kDependentException（従属の例外と同じ位置）
    uint64_t kind;

    n_unwind_exception unwindHeader;
};

// 従属の例外：std::exception_ptr から投げ直す例外。主の例外と同じ並びで、referenceCount の位置が primaryException。
struct alignas(max_align_t) _LIBCXXABI_HIDDEN __cxa_dependent_exception {
    uint64_t reserved;
    void* primaryException;

    std::type_info *exceptionType;
    void (_LIBCXXABI_DTOR_FUNC *exceptionDestructor)(void *);
    std::unexpected_handler unexpectedHandler;
    std::terminate_handler terminateHandler;

    __cxa_exception *nextException;

    int64_t handlerCount;

    void *adjustedPtr;

    uint64_t kind;

    n_unwind_exception unwindHeader;
};

static_assert(sizeof(__cxa_exception) == sizeof(__cxa_dependent_exception),
              "__cxa_exception と __cxa_dependent_exception は同じ大きさ");
static_assert(offsetof(__cxa_exception, referenceCount) == offsetof(__cxa_dependent_exception, primaryException),
              "referenceCount と primaryException は同じ位置");
static_assert(offsetof(__cxa_exception, handlerCount) == offsetof(__cxa_dependent_exception, handlerCount),
              "handlerCount は同じ位置");
static_assert(offsetof(__cxa_exception, kind) == offsetof(__cxa_dependent_exception, kind), "kind は同じ位置");
static_assert(offsetof(__cxa_exception, unwindHeader) + sizeof(n_unwind_exception) == sizeof(__cxa_exception),
              "unwindHeader は頭の終わりにある（その直後が投げた物）");
static_assert(offsetof(__cxa_dependent_exception, unwindHeader) + sizeof(n_unwind_exception) ==
                  sizeof(__cxa_dependent_exception),
              "unwindHeader は頭の終わりにある（その直後が投げた物）");
static_assert(sizeof(__cxa_exception) % alignof(max_align_t) == 0, "投げた物が alignof(max_align_t) に揃う");
// clang は、巻き戻しの頭の大きさを 32（getSizeOfUnwindException）、投げた物の位置合わせを 16（getExnObjectAlignment）と
// 仮定して catch の引数を求める。
static_assert(sizeof(n_unwind_exception) == 32, "clang が仮定する巻き戻しの頭の大きさ");
static_assert(alignof(max_align_t) == 16, "clang が仮定する投げた物の位置合わせ");

struct _LIBCXXABI_HIDDEN __cxa_eh_globals {
    __cxa_exception *   caughtExceptions;
    uint64_t            uncaughtExceptions;
};

extern "C" _LIBCXXABI_FUNC_VIS __cxa_eh_globals * __cxa_get_globals      ();
extern "C" _LIBCXXABI_FUNC_VIS __cxa_eh_globals * __cxa_get_globals_fast ();

extern "C" _LIBCXXABI_FUNC_VIS void * __cxa_allocate_dependent_exception ();
extern "C" _LIBCXXABI_FUNC_VIS void __cxa_free_dependent_exception (void * dependent_exception);

}  // namespace __cxxabiv1

#endif // _CXA_EXCEPTION_H
