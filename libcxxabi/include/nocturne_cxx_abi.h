/* SPDX-FileCopyrightText: Nocturne contributors
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/* Nocturne の C++ の ABI のうち、cxx.NLIB のランタイムと libc++ が共に使う形（docs/nocturne-cxx-abi.md の 2 章、4 章、
   7 章）。cxx.NLIB を組む翻訳単位だけが取り込む。 */

#ifndef NOCTURNE_CXX_ABI_H
#define NOCTURNE_CXX_ABI_H

#include <stddef.h>
#include <stdint.h>

#include <nocturne/core/unwind.h>

/* 定義する翻訳単位（libc++abi）はエクスポートにする。libc++ の翻訳単位は同じイメージの中の参照なので、印を付けない
   （docs/nocturne-clang-cli.md の 2.2）。 */
#if defined(_LIBCXXABI_BUILDING_LIBRARY)
#  define N_CXX_ABI_API [[nocturne::export]]
#else
#  define N_CXX_ABI_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* struct n_unwind_exception の language：ASCII の "C++" を 8 byte の語に置き、残りは 0（docs/nocturne-native-abi.md の §0）。 */
#define N_CXX_EXCEPTION_LANGUAGE ((uint64_t)0x2B2B43)

/* ---- 2 章 メンバーへのポインター ---- */

/* 2.1：データのメンバーへのポインターの空の値。 */
#define N_CXX_MEMBER_DATA_NULL INT64_MIN

/* 2.2：メンバー関数へのポインター。空の値は { 0, 0, 0 }。 */
struct n_cxx_member_fn_ptr {
    uint64_t target;      /* kind が 0：関数の番地。kind が 1：vtable の methods[] の項の番号 */
    int64_t  this_adjust; /* 呼ぶ前に this へ足す byte 数 */
    uint64_t kind;        /* 0 は非仮想（target が 0 なら空）、1 は仮想 */
};

/* ---- 3.2 vtable の vptr からの位置（byte） ---- */

enum : int64_t {
    N_CXX_VTABLE_OFFSET_TO_TOP = -16, /* この部分オブジェクトから最派生のオブジェクトの先頭までの byte 数 */
    N_CXX_VTABLE_TYPE_REL      = -8,  /* vptr から型の記録までの相対の位置（0 は型の記録が無い） */
};

/* ---- 4.2 型の記録 ---- */

enum n_cxx_type_kind : uint64_t {
    N_CXX_TYPE_SCALAR     = 1, /* 基本の型、void、nullptr_t */
    N_CXX_TYPE_ARRAY      = 2,
    N_CXX_TYPE_FUNCTION   = 3,
    N_CXX_TYPE_ENUM       = 4,
    N_CXX_TYPE_RECORD     = 5, /* struct、class、union */
    N_CXX_TYPE_POINTER    = 6, /* T * */
    N_CXX_TYPE_MEMBER_PTR = 7, /* T C::* */
};

enum n_cxx_type_flags : uint64_t {
    N_CXX_TYPE_CONST    = 1ull << 0, /* ポインターの先の const */
    N_CXX_TYPE_VOLATILE = 1ull << 1,
    N_CXX_TYPE_RESTRICT = 1ull << 2,
    N_CXX_TYPE_NOEXCEPT = 1ull << 3,
    N_CXX_TYPE_DIAMOND  = 1ull << 4, /* 仮想基底か、重なる基底を持つ */
};

struct n_cxx_type { /* std::type_info と同じ配置 */
    uint64_t kind;       /* enum n_cxx_type_kind */
    uint64_t flags;      /* enum n_cxx_type_flags */
    int64_t  name_rel;   /* 自分の先頭から、型の名前（UTF-8）への自己相対の位置。名前の後ろに 1 byte の 0 がある */
    uint64_t name_bytes; /* 名前の byte 数（終わりの 0 を含まない） */
};

enum n_cxx_base_flags : uint64_t {
    N_CXX_BASE_VIRTUAL = 1ull << 0,
    N_CXX_BASE_PUBLIC  = 1ull << 1,
};

struct n_cxx_base_entry {
    int64_t  type_rel; /* 自分の先頭から、基底の n_cxx_type への自己相対の位置 */
    int64_t  location; /* 非仮想：byte 数。仮想：vptr からの負の byte 数 */
    uint64_t flags;    /* enum n_cxx_base_flags */
};

struct n_cxx_record_type {
    struct n_cxx_type head;
    uint64_t base_count;
    int64_t  bases_rel;   /* 自分の先頭から n_cxx_base_entry[] への自己相対の位置（0 は基底が無い） */
    int64_t  destroy_rel; /* 自分の先頭から、オブジェクトを壊す関数 void (void *) への自己相対の位置（0 は破棄が自明） */
};

struct n_cxx_pointer_type {
    struct n_cxx_type head;
    int64_t pointee_rel; /* 自分の先頭から、先の型の n_cxx_type への自己相対の位置 */
};

struct n_cxx_member_ptr_type {
    struct n_cxx_type head;
    int64_t pointee_rel; /* 自分の先頭から、メンバーの型への自己相対の位置 */
    int64_t record_rel;  /* 自分の先頭から、クラスの型への自己相対の位置 */
};

static_assert(sizeof(struct n_cxx_member_fn_ptr) == 24 && alignof(struct n_cxx_member_fn_ptr) == 8);
static_assert(sizeof(struct n_cxx_type) == 32 && alignof(struct n_cxx_type) == 8);
static_assert(sizeof(struct n_cxx_base_entry) == 24 && alignof(struct n_cxx_base_entry) == 8);
static_assert(sizeof(struct n_cxx_record_type) == 56 && alignof(struct n_cxx_record_type) == 8);
static_assert(sizeof(struct n_cxx_pointer_type) == 40 && alignof(struct n_cxx_pointer_type) == 8);
static_assert(sizeof(struct n_cxx_member_ptr_type) == 48 && alignof(struct n_cxx_member_ptr_type) == 8);

/* ---- 7 章 ランタイムの関数 ---- */

enum n_cxx_panic_reason : uint64_t {
    N_CXX_PANIC_TERMINATE       = 1,
    N_CXX_PANIC_PURE_VIRTUAL    = 2,
    N_CXX_PANIC_DELETED_VIRTUAL = 3,
    N_CXX_PANIC_BAD_CAST        = 4,
    N_CXX_PANIC_BAD_TYPEID      = 5,
    N_CXX_PANIC_BAD_ARRAY_LEN   = 6,
};

/* n_cxx_cast の known_offset */
enum n_cxx_cast_hint : int64_t {
    N_CXX_CAST_UNKNOWN         = -1, /* 実行の時に型の記録をたどる（仮想基底、多重継承、横へのキャスト） */
    N_CXX_CAST_NOT_PUBLIC_BASE = -2, /* src は dst の公開の基底でないと、組む時に決まる */
    /* 0 以上：src は dst の一つだけの公開で非仮想の基底で、(uint8_t *)dst_ptr + known_offset == (uint8_t *)src_ptr */
};

/* n_exc_enter の mode */
enum n_exc_enter_mode : uint64_t {
    N_EXC_ENTER_CATCH = 0, /* 捕まえ始め、調整したポインターを返す */
    N_EXC_ENTER_PEEK  = 1, /* 値で捕まえる写しの前に、調整したポインターを見る */
};

N_CXX_ABI_API void *n_exc_prepare(uint64_t payload_bytes, uint64_t payload_align, const struct n_cxx_type *type);
N_CXX_ABI_API void n_exc_discard(void *payload);
N_CXX_ABI_API [[noreturn]] void n_exc_raise(void *payload);
N_CXX_ABI_API void *n_exc_enter(struct n_unwind_exception *ex, uint64_t mode);
N_CXX_ABI_API void n_exc_leave(void);
N_CXX_ABI_API uint64_t n_exc_match(struct n_unwind_exception *ex, const void *catch_type);
N_CXX_ABI_API void n_exc_drop(struct n_unwind_exception *ex);
N_CXX_ABI_API [[noreturn]] void n_cxx_panic(uint64_t reason);
N_CXX_ABI_API [[noreturn]] void n_cxx_panic_terminate(void);
N_CXX_ABI_API [[noreturn]] void n_cxx_panic_pure_virtual(void);
N_CXX_ABI_API [[noreturn]] void n_cxx_panic_deleted_virtual(void);
N_CXX_ABI_API void *n_cxx_cast(const void *obj, const struct n_cxx_type *src, const struct n_cxx_type *dst,
                               int64_t known_offset);
N_CXX_ABI_API uint64_t n_once_enter(uint64_t *gate);
N_CXX_ABI_API void n_once_leave(uint64_t *gate, uint64_t succeeded);

/* ---- libc++ の std::exception_ptr と std::uncaught_exceptions が使う、cxx.NLIB の中の関数（エクスポートしない） ---- */

/* 例外のオブジェクトの参照の数を増やす、減らす。0 になったら壊して解放する。NULL は何もしない。 */
void n_exc_inc_ref(void *payload);
void n_exc_dec_ref(void *payload);
/* 今捕まえている C++ の例外のオブジェクトの番地を、参照の数を一つ増やして返す。無いか、ほかのランタイムの例外なら NULL。 */
void *n_exc_current_primary(void);
/* payload の例外のオブジェクトを、写さずにもう一度投げる。捕まえるフレームが無いか、payload が NULL なら std::terminate。 */
[[noreturn]] void n_exc_rethrow_primary(void *payload);
/* 呼んだスレッドで、投げてまだ捕まえていない C++ の例外の数。 */
uint64_t n_exc_uncaught_count(void);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* NOCTURNE_CXX_ABI_H */
