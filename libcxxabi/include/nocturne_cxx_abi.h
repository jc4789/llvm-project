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

/* =========================================================================
 * §1.2 Single Destructor Mode Argument
 * ========================================================================= */
enum n_cxx_dtor_mode : uint64_t {
    N_CXX_DTOR_SUBOBJECT = 0, /* Destroy members and non-virtual bases only */
    N_CXX_DTOR_COMPLETE  = 1, /* Also destroy virtual bases */
    N_CXX_DTOR_DELETE    = 2, /* Also deallocate storage via operator delete */
};

/* =========================================================================
 * §2 Member Pointers
 * ========================================================================= */

/* §2.1 Null representation for 64-bit pointer-to-data-member (int64_t offset). */
#define N_CXX_MEMBER_DATA_PTR_NULL INT64_MIN

/* §2.2 Pointer to Member Function (24 bytes, align 8). */
struct n_cxx_member_fn_ptr {
    uint64_t target;      /* kind == 0: function address (0 = null); kind == 1: vtable.methods[] index (0-based) */
    int64_t  this_adjust; /* Signed byte offset added to `this` before call */
    uint64_t kind;        /* 0 = non-virtual (or null), 1 = virtual */
};

static_assert(sizeof(struct n_cxx_member_fn_ptr) == 24,
              "struct n_cxx_member_fn_ptr must be 24 bytes");
static_assert(alignof(struct n_cxx_member_fn_ptr) == 8,
              "struct n_cxx_member_fn_ptr must be 8-byte aligned");

/* =========================================================================
 * §3 Virtual Function Table (32-byte positive-offset header + methods[])
 * ========================================================================= */
struct n_cxx_type;

struct n_cxx_vtable {
    int64_t offset_to_top; /* +0:  signed byte offset to complete object start */
    int64_t type_rel;      /* +8:  &vtable-relative offset to n_cxx_type (0 if RTTI disabled) */
    int64_t vbases_rel;    /* +16: &vtable-relative offset to int64_t vbase_offsets[] (0 if none) */
    int64_t vcalls_rel;    /* +24: &vtable-relative offset to int64_t vcall_offsets[] (0 if none) */
#if defined(__cplusplus) && (defined(__clang__) || defined(__GNUC__))
    __extension__
#endif
    int64_t methods[];     /* +32 + 8*i: &vtable-relative offset to virtual method i */
};

static_assert(sizeof(struct n_cxx_vtable) == 32,
              "struct n_cxx_vtable header must be 32 bytes");
static_assert(alignof(struct n_cxx_vtable) == 8,
              "struct n_cxx_vtable must be 8-byte aligned");
static_assert(offsetof(struct n_cxx_vtable, offset_to_top) == 0,
              "n_cxx_vtable.offset_to_top must be at +0");
static_assert(offsetof(struct n_cxx_vtable, type_rel) == 8,
              "n_cxx_vtable.type_rel must be at +8");
static_assert(offsetof(struct n_cxx_vtable, vbases_rel) == 16,
              "n_cxx_vtable.vbases_rel must be at +16");
static_assert(offsetof(struct n_cxx_vtable, vcalls_rel) == 24,
              "n_cxx_vtable.vcalls_rel must be at +24");
static_assert(offsetof(struct n_cxx_vtable, methods) == 32,
              "n_cxx_vtable.methods must start at +32");

/* =========================================================================
 * §4 RTTI — Flat 64-bit Self-Relative Type Descriptors
 * ========================================================================= */
enum n_cxx_type_kind : uint64_t {
    N_CXX_TYPE_SCALAR     = 1,
    N_CXX_TYPE_ARRAY      = 2,
    N_CXX_TYPE_FUNCTION   = 3,
    N_CXX_TYPE_ENUM       = 4,
    N_CXX_TYPE_RECORD     = 5,
    N_CXX_TYPE_POINTER    = 6,
    N_CXX_TYPE_MEMBER_PTR = 7,
};

enum n_cxx_type_flags : uint64_t {
    N_CXX_TYPE_INTERNAL   = 1ULL << 0, /* Internal linkage: equal by address only */
    N_CXX_TYPE_CONST      = 1ULL << 1, /* POINTER / MEMBER_PTR qualification */
    N_CXX_TYPE_VOLATILE   = 1ULL << 2,
    N_CXX_TYPE_RESTRICT   = 1ULL << 3,
    N_CXX_TYPE_INCOMPLETE = 1ULL << 4,
    N_CXX_TYPE_NOEXCEPT   = 1ULL << 5,
    N_CXX_TYPE_DIAMOND    = 1ULL << 6, /* RECORD: has virtual or repeated base */
};

enum n_cxx_base_flags : uint64_t {
    N_CXX_BASE_VIRTUAL = 1ULL << 0,
    N_CXX_BASE_PUBLIC  = 1ULL << 1,
};

/* Common header for all RTTI descriptors (40 bytes, align 8). */
struct n_cxx_type {
    uint64_t kind;       /* enum n_cxx_type_kind */
    uint64_t flags;      /* enum n_cxx_type_flags */
    int64_t  name_rel;   /* Self-relative offset (&self base) to UTF-8 canonical type name */
    uint64_t name_bytes; /* Byte length of canonical type name (excluding trailing 0) */
    uint64_t name_hash;  /* FNV-1a 64-bit hash of name[0..name_bytes) */
};

/* Direct base class entry (24 bytes, align 8). */
struct n_cxx_base_entry {
    int64_t  type_rel;   /* Self-relative offset (&self base) to base n_cxx_type */
    int64_t  location;   /* Non-virtual: byte offset from derived; Virtual: 0-based index in vtable.vbases[] */
    uint64_t flags;      /* enum n_cxx_base_flags */
};

/* N_CXX_TYPE_RECORD descriptor (56 bytes, align 8). */
struct n_cxx_record_type {
    struct n_cxx_type head;
    uint64_t base_count; /* Number of direct base classes */
    int64_t  bases_rel;  /* Self-relative offset (&self base) to n_cxx_base_entry[base_count] (0 if none) */
};

/* N_CXX_TYPE_POINTER descriptor (48 bytes, align 8). */
struct n_cxx_pointer_type {
    struct n_cxx_type head;
    int64_t  pointee_rel; /* Self-relative offset (&self base) to pointee n_cxx_type */
};

/* N_CXX_TYPE_MEMBER_PTR descriptor (56 bytes, align 8). */
struct n_cxx_member_ptr_type {
    struct n_cxx_type head;
    int64_t  pointee_rel; /* Self-relative offset (&self base) to member type n_cxx_type */
    int64_t  record_rel;  /* Self-relative offset (&self base) to containing class n_cxx_type */
};

static_assert(sizeof(struct n_cxx_type) == 40,
              "struct n_cxx_type must be 40 bytes");
static_assert(alignof(struct n_cxx_type) == 8,
              "struct n_cxx_type must be 8-byte aligned");
static_assert(offsetof(struct n_cxx_type, name_bytes) == 24,
              "n_cxx_type.name_bytes must be at +24");
static_assert(offsetof(struct n_cxx_type, name_hash) == 32,
              "n_cxx_type.name_hash must be at +32");
static_assert(sizeof(struct n_cxx_base_entry) == 24,
              "struct n_cxx_base_entry must be 24 bytes");
static_assert(alignof(struct n_cxx_base_entry) == 8,
              "struct n_cxx_base_entry must be 8-byte aligned");
static_assert(sizeof(struct n_cxx_record_type) == 56,
              "struct n_cxx_record_type must be 56 bytes");
static_assert(alignof(struct n_cxx_record_type) == 8,
              "struct n_cxx_record_type must be 8-byte aligned");
static_assert(sizeof(struct n_cxx_pointer_type) == 48,
              "struct n_cxx_pointer_type must be 48 bytes");
static_assert(alignof(struct n_cxx_pointer_type) == 8,
              "struct n_cxx_pointer_type must be 8-byte aligned");
static_assert(sizeof(struct n_cxx_member_ptr_type) == 56,
              "struct n_cxx_member_ptr_type must be 56 bytes");
static_assert(alignof(struct n_cxx_member_ptr_type) == 8,
              "struct n_cxx_member_ptr_type must be 8-byte aligned");

static inline const struct n_cxx_type *
n_cxx_vtable_type(const struct n_cxx_vtable *vt) {
    if (!vt || vt->type_rel == 0)
        return (const struct n_cxx_type *)0;
    return (const struct n_cxx_type *)((const uint8_t *)vt + vt->type_rel);
}

static inline const int64_t *
n_cxx_vtable_vbases(const struct n_cxx_vtable *vt) {
    if (!vt || vt->vbases_rel == 0)
        return (const int64_t *)0;
    return (const int64_t *)((const uint8_t *)vt + vt->vbases_rel);
}

static inline const int64_t *
n_cxx_vtable_vcalls(const struct n_cxx_vtable *vt) {
    if (!vt || vt->vcalls_rel == 0)
        return (const int64_t *)0;
    return (const int64_t *)((const uint8_t *)vt + vt->vcalls_rel);
}

static inline const char *n_cxx_type_name(const struct n_cxx_type *ti) {
    if (!ti || ti->name_rel == 0)
        return "";
    return (const char *)ti + ti->name_rel;
}

static inline const struct n_cxx_base_entry *
n_cxx_record_bases(const struct n_cxx_record_type *rec) {
    if (!rec || rec->base_count == 0 || rec->bases_rel == 0)
        return (const struct n_cxx_base_entry *)0;
    return (const struct n_cxx_base_entry *)((const uint8_t *)rec + rec->bases_rel);
}

static inline const struct n_cxx_type *
n_cxx_base_type(const struct n_cxx_base_entry *base) {
    return (const struct n_cxx_type *)((const uint8_t *)base + base->type_rel);
}

static inline const struct n_cxx_type *
n_cxx_pointer_pointee(const struct n_cxx_pointer_type *ptr) {
    return (const struct n_cxx_type *)((const uint8_t *)ptr + ptr->pointee_rel);
}

static inline const struct n_cxx_type *
n_cxx_member_ptr_pointee(const struct n_cxx_member_ptr_type *mp) {
    return (const struct n_cxx_type *)((const uint8_t *)mp + mp->pointee_rel);
}

static inline const struct n_cxx_type *
n_cxx_member_ptr_record(const struct n_cxx_member_ptr_type *mp) {
    return (const struct n_cxx_type *)((const uint8_t *)mp + mp->record_rel);
}

/* =========================================================================
 * §6.2 new[] / delete[] Array Allocation Header (16 bytes, align 16)
 * ========================================================================= */
struct N_CXX_ALIGNAS(16) n_cxx_array_header {
    uint64_t count;        /* Number of array elements */
    uint64_t header_bytes; /* Bytes from allocation start to element 0 (alignTo(16, alignof(T))) */
};

static_assert(sizeof(struct n_cxx_array_header) == 16,
              "struct n_cxx_array_header must be 16 bytes");
static_assert(alignof(struct n_cxx_array_header) == 16,
              "struct n_cxx_array_header must be 16-byte aligned");
static_assert(offsetof(struct n_cxx_array_header, count) == 0,
              "n_cxx_array_header.count must be at +0");
static_assert(offsetof(struct n_cxx_array_header, header_bytes) == 8,
              "n_cxx_array_header.header_bytes must be at +8");

/* =========================================================================
 * §7 Panic Reasons & Exception Header (112 bytes, 16-byte aligned;
 *    unwind sits immediately before the thrown object payload)
 * ========================================================================= */
enum n_cxx_panic_reason : uint64_t {
    N_CXX_PANIC_TERMINATE       = 1,
    N_CXX_PANIC_PURE_VIRTUAL    = 2,
    N_CXX_PANIC_DELETED_VIRTUAL = 3,
    N_CXX_PANIC_BAD_CAST        = 4,
    N_CXX_PANIC_BAD_TYPEID      = 5,
    N_CXX_PANIC_BAD_ARRAY_LEN   = 6,
};

enum n_exc_enter_mode : uint64_t {
    N_EXC_ENTER_CATCH = 0, /* Begin catch handler and return adjusted pointer */
    N_EXC_ENTER_PEEK  = 1, /* Peek adjusted pointer before catch-by-value copy */
};

enum n_cxx_exception_kind : uint64_t {
    N_CXX_EXCEPTION_PRIMARY   = 0,
    N_CXX_EXCEPTION_DEPENDENT = 1,
};

struct N_CXX_ALIGNAS(16) n_cxx_exception_header {
    uint64_t                        ref_count;
    int64_t                         handler_count;
    const struct n_cxx_type        *type;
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
N_CXX_ABI_VIS void *n_exc_prepare(uint64_t payload_bytes,
                                  const struct n_cxx_type *type,
                                  void (*dtor)(void *));
N_CXX_ABI_VIS void  n_exc_discard(void *payload);
N_CXX_ABI_VIS N_CXX_NORETURN void n_exc_raise(void *payload);
N_CXX_ABI_VIS void    *n_exc_enter(struct n_unwind_exception *ex, uint64_t mode);
N_CXX_ABI_VIS void     n_exc_leave(void);
N_CXX_ABI_VIS uint64_t n_exc_match(struct n_unwind_exception *ex, const void *catch_type);

N_CXX_ABI_VIS N_CXX_NORETURN void n_cxx_panic(uint64_t reason);
N_CXX_ABI_VIS N_CXX_NORETURN void n_cxx_panic_terminate(void);
N_CXX_ABI_VIS N_CXX_NORETURN void n_cxx_panic_pure_virtual(void);
N_CXX_ABI_VIS N_CXX_NORETURN void n_cxx_panic_deleted_virtual(void);

N_CXX_ABI_VIS void *n_cxx_cast(const void *obj,
                               const struct n_cxx_type *src,
                               const struct n_cxx_type *dst);

N_CXX_ABI_VIS uint64_t n_once_enter(uint64_t *gate);
N_CXX_ABI_VIS void     n_once_leave(uint64_t *gate, uint64_t succeeded);

/* Supporting native C++ runtime helpers for std::exception_ptr & uncaught_exceptions. */
N_CXX_ABI_VIS uint64_t n_exc_uncaught_count(void);
N_CXX_ABI_VIS const struct n_cxx_type *n_exc_current_type(void);
N_CXX_ABI_VIS void  n_exc_inc_ref(void *payload);
N_CXX_ABI_VIS void  n_exc_dec_ref(void *payload);
N_CXX_ABI_VIS void *n_exc_current_primary(void);
N_CXX_ABI_VIS void  n_exc_rethrow_primary(void *payload);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* NOCTURNE_CXX_ABI_H */
