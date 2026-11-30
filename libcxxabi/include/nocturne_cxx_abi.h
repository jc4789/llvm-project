/* SPDX-FileCopyrightText: Nocturne contributors
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/* Nocturne native 64-bit C++ ABI runtime interface (docs/nocturne-cxx-abi.md).
 * Clean C23 / C++23 header — zero Itanium / Microsoft / POSIX ABI baggage.
 */

#ifndef NOCTURNE_CXX_ABI_H
#define NOCTURNE_CXX_ABI_H

#include <stddef.h>
#include <stdint.h>

#if defined(__has_include)
#  if __has_include(<nocturne/core/unwind.h>)
#    include <nocturne/core/unwind.h>
#    define N_CXX_HAS_CORE_UNWIND_H 1
#  endif
#endif

#if defined(_LIBCXXABI_DISABLE_VISIBILITY_ANNOTATIONS)
#  define N_CXX_ABI_VIS
#elif defined(__GNUC__) || defined(__clang__)
#  define N_CXX_ABI_VIS __attribute__((__visibility__("default")))
#else
#  define N_CXX_ABI_VIS
#endif

#if defined(__cplusplus) || (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202311L)
#  define N_CXX_NORETURN [[noreturn]]
#  define N_CXX_ALIGNAS(n) alignas(n)
#else
#  define N_CXX_NORETURN _Noreturn
#  define N_CXX_ALIGNAS(n) _Alignas(n)
#endif

#ifdef __cplusplus
extern "C" {
#endif

#ifndef N_CXX_HAS_CORE_UNWIND_H
/* docs/nocturne-native-abi.md §0: native 64-bit unwind exception header (32 bytes). */
struct n_unwind_exception {
    uint64_t language;
    void (*discard)(struct n_unwind_exception *exception);
    uint64_t target;
    uint64_t reserved;
};

void n_unwind_raise(struct n_unwind_exception *exception);
N_CXX_NORETURN void n_unwind_resume(struct n_unwind_exception *exception);
#endif

/* ASCII "C++" in little-endian 64-bit word (upper 5 bytes zero). */
#define N_CXX_EXCEPTION_LANGUAGE ((uint64_t)0x00000000002B2B43ULL)

/* Null representation for 64-bit pointer-to-data-member (docs/nocturne-cxx-abi.md §2.1). */
#define N_CXX_MEMBER_DATA_PTR_NULL INT64_MIN

/* =========================================================================
 * §2.2 Pointer to Member Function (24 bytes, align 8)
 * ========================================================================= */
struct n_cxx_member_fn_ptr {
    uint64_t target;      /* kind == 0: function address (0 = null); kind == 1: vtable byte offset */
    int64_t  this_adjust; /* Signed byte offset added to `this` before call */
    uint64_t kind;        /* 0 = non-virtual (or null), 1 = virtual */
};

static_assert(sizeof(struct n_cxx_member_fn_ptr) == 24,
              "struct n_cxx_member_fn_ptr must be 24 bytes");
static_assert(alignof(struct n_cxx_member_fn_ptr) == 8,
              "struct n_cxx_member_fn_ptr must be 8-byte aligned");

/* =========================================================================
 * §4 RTTI — Flat 64-bit Self-Relative Type Descriptors
 * ========================================================================= */
enum n_cxx_type_kind : uint64_t {
    N_CXX_TYPE_FUNDAMENTAL = 1,
    N_CXX_TYPE_ARRAY       = 2,
    N_CXX_TYPE_FUNCTION    = 3,
    N_CXX_TYPE_ENUM        = 4,
    N_CXX_TYPE_CLASS       = 5,
    N_CXX_TYPE_POINTER     = 6,
    N_CXX_TYPE_MEMBER_PTR  = 7,
};

enum n_cxx_type_flags : uint64_t {
    N_CXX_TYPE_INTERNAL   = 1ULL << 0, /* Internal linkage: equal by address only */
    N_CXX_TYPE_CONST      = 1ULL << 1, /* POINTER / MEMBER_PTR qualification */
    N_CXX_TYPE_VOLATILE   = 1ULL << 2,
    N_CXX_TYPE_RESTRICT   = 1ULL << 3,
    N_CXX_TYPE_INCOMPLETE = 1ULL << 4,
    N_CXX_TYPE_NOEXCEPT   = 1ULL << 5,
    N_CXX_TYPE_DIAMOND    = 1ULL << 6, /* CLASS: has virtual or repeated base */
};

enum n_cxx_base_flags : uint64_t {
    N_CXX_BASE_VIRTUAL = 1ULL << 0,
    N_CXX_BASE_PUBLIC  = 1ULL << 1,
};

/* Common header for all RTTI descriptors (32 bytes, align 8). */
struct n_cxx_type_info {
    uint64_t kind;      /* enum n_cxx_type_kind */
    uint64_t flags;     /* enum n_cxx_type_flags */
    int64_t  name_rel;  /* Self-relative offset (&self base) to NUL-terminated UTF-8 canonical name */
    uint64_t name_hash; /* FNV-1a 64-bit hash of canonical type name */
};

/* Direct base class entry (24 bytes, align 8). */
struct n_cxx_base_info {
    int64_t  type_rel; /* Self-relative offset (&self base) to base n_cxx_type_info */
    int64_t  offset;   /* Non-virtual: byte offset from derived; Virtual: vbase slot byte offset in vtable */
    uint64_t flags;    /* enum n_cxx_base_flags */
};

/* N_CXX_TYPE_CLASS descriptor (48 bytes, align 8). */
struct n_cxx_class_type_info {
    struct n_cxx_type_info head;
    uint64_t base_count; /* Number of direct base classes */
    int64_t  bases_rel;  /* Self-relative offset (&self base) to n_cxx_base_info[base_count] (0 if none) */
};

/* N_CXX_TYPE_POINTER descriptor (40 bytes, align 8). */
struct n_cxx_pointer_type_info {
    struct n_cxx_type_info head;
    int64_t pointee_rel; /* Self-relative offset (&self base) to pointee n_cxx_type_info */
};

/* N_CXX_TYPE_MEMBER_PTR descriptor (48 bytes, align 8). */
struct n_cxx_member_ptr_type_info {
    struct n_cxx_type_info head;
    int64_t pointee_rel; /* Self-relative offset (&self base) to member type n_cxx_type_info */
    int64_t class_rel;   /* Self-relative offset (&self base) to containing class n_cxx_type_info */
};

static_assert(sizeof(struct n_cxx_type_info) == 32,
              "struct n_cxx_type_info must be 32 bytes");
static_assert(sizeof(struct n_cxx_base_info) == 24,
              "struct n_cxx_base_info must be 24 bytes");
static_assert(sizeof(struct n_cxx_class_type_info) == 48,
              "struct n_cxx_class_type_info must be 48 bytes");
static_assert(sizeof(struct n_cxx_pointer_type_info) == 40,
              "struct n_cxx_pointer_type_info must be 40 bytes");
static_assert(sizeof(struct n_cxx_member_ptr_type_info) == 48,
              "struct n_cxx_member_ptr_type_info must be 48 bytes");

static inline const char *n_cxx_type_name(const struct n_cxx_type_info *ti) {
    if (!ti || ti->name_rel == 0)
        return "";
    return (const char *)ti + ti->name_rel;
}

static inline const struct n_cxx_base_info *
n_cxx_class_bases(const struct n_cxx_class_type_info *cls) {
    if (!cls || cls->base_count == 0 || cls->bases_rel == 0)
        return (const struct n_cxx_base_info *)0;
    return (const struct n_cxx_base_info *)((const uint8_t *)cls + cls->bases_rel);
}

static inline const struct n_cxx_type_info *
n_cxx_base_type(const struct n_cxx_base_info *base) {
    return (const struct n_cxx_type_info *)((const uint8_t *)base + base->type_rel);
}

static inline const struct n_cxx_type_info *
n_cxx_pointer_pointee(const struct n_cxx_pointer_type_info *ptr) {
    return (const struct n_cxx_type_info *)((const uint8_t *)ptr + ptr->pointee_rel);
}

static inline const struct n_cxx_type_info *
n_cxx_member_ptr_pointee(const struct n_cxx_member_ptr_type_info *mp) {
    return (const struct n_cxx_type_info *)((const uint8_t *)mp + mp->pointee_rel);
}

static inline const struct n_cxx_type_info *
n_cxx_member_ptr_class(const struct n_cxx_member_ptr_type_info *mp) {
    return (const struct n_cxx_type_info *)((const uint8_t *)mp + mp->class_rel);
}

/* =========================================================================
 * §7 Exception Header (112 bytes, 16-byte aligned; unwind sits immediately
 *    before the thrown object payload)
 * ========================================================================= */
enum n_cxx_exception_kind : uint64_t {
    N_CXX_EXCEPTION_PRIMARY   = 0,
    N_CXX_EXCEPTION_DEPENDENT = 1,
};

struct N_CXX_ALIGNAS(16) n_cxx_exception_header {
    uint64_t                        ref_count;
    int64_t                         handler_count;
    const struct n_cxx_type_info   *type;
    void                          (*dtor)(void *);
    void                           *adjusted_ptr;
    struct n_cxx_exception_header  *next_caught;
    void                          (*terminate_handler)(void);
    void                          (*unexpected_handler)(void);
    uint64_t                        kind;           /* enum n_cxx_exception_kind */
    void                           *primary_object; /* Thrown object (for primary & dependent) */
    struct n_unwind_exception       unwind;         /* Must be last: payload starts at &unwind + 1 */
};

static_assert(sizeof(struct n_unwind_exception) == 32,
              "struct n_unwind_exception must be 32 bytes");
static_assert(sizeof(struct n_cxx_exception_header) == 112,
              "struct n_cxx_exception_header must be 112 bytes");
static_assert(alignof(struct n_cxx_exception_header) == 16,
              "struct n_cxx_exception_header must be 16-byte aligned");
static_assert(sizeof(struct n_cxx_exception_header) % 16 == 0,
              "thrown object payload must remain 16-byte aligned");
static_assert(offsetof(struct n_cxx_exception_header, unwind) + sizeof(struct n_unwind_exception) ==
                  sizeof(struct n_cxx_exception_header),
              "unwind must lie immediately before the thrown object payload");

/* =========================================================================
 * §7 Runtime ABI Functions (cxx.NLIB)
 * ========================================================================= */
N_CXX_ABI_VIS void *n_cxx_alloc_exception(uint64_t bytes);
N_CXX_ABI_VIS void  n_cxx_free_exception(void *obj);
N_CXX_ABI_VIS N_CXX_NORETURN void n_cxx_throw(void *obj,
                                              const struct n_cxx_type_info *type,
                                              void (*dtor)(void *));
N_CXX_ABI_VIS N_CXX_NORETURN void n_cxx_rethrow(void);
N_CXX_ABI_VIS void    *n_cxx_begin_catch(struct n_unwind_exception *ex);
N_CXX_ABI_VIS void     n_cxx_end_catch(void);
N_CXX_ABI_VIS void    *n_cxx_get_exception_ptr(struct n_unwind_exception *ex);
N_CXX_ABI_VIS uint64_t n_cxx_unwind_match(struct n_unwind_exception *ex, const void *type);

N_CXX_ABI_VIS N_CXX_NORETURN void n_cxx_terminate(void);
N_CXX_ABI_VIS N_CXX_NORETURN void n_cxx_pure_virtual(void);
N_CXX_ABI_VIS N_CXX_NORETURN void n_cxx_deleted_virtual(void);
N_CXX_ABI_VIS N_CXX_NORETURN void n_cxx_bad_cast(void);
N_CXX_ABI_VIS N_CXX_NORETURN void n_cxx_bad_typeid(void);
N_CXX_ABI_VIS N_CXX_NORETURN void n_cxx_bad_array_new_length(void);

N_CXX_ABI_VIS void *n_cxx_dynamic_cast(const void *sub,
                                       const struct n_cxx_type_info *src,
                                       const struct n_cxx_type_info *dst,
                                       int64_t src2dst_hint);

N_CXX_ABI_VIS uint64_t n_cxx_guard_acquire(uint64_t *guard);
N_CXX_ABI_VIS void     n_cxx_guard_release(uint64_t *guard);
N_CXX_ABI_VIS void     n_cxx_guard_abort(uint64_t *guard);

/* Supporting native C++ runtime helpers for std::exception_ptr & uncaught_exceptions. */
N_CXX_ABI_VIS uint64_t n_cxx_uncaught_exceptions(void);
N_CXX_ABI_VIS const struct n_cxx_type_info *n_cxx_current_exception_type(void);
N_CXX_ABI_VIS struct n_cxx_exception_header *
n_cxx_init_primary_exception(void *obj, const struct n_cxx_type_info *type, void (*dtor)(void *));
N_CXX_ABI_VIS void  n_cxx_inc_exception_refcount(void *obj);
N_CXX_ABI_VIS void  n_cxx_dec_exception_refcount(void *obj);
N_CXX_ABI_VIS void *n_cxx_current_primary_exception(void);
N_CXX_ABI_VIS void  n_cxx_rethrow_primary_exception(void *obj);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* NOCTURNE_CXX_ABI_H */
