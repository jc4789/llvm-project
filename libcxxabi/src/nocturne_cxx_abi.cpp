//===----------------------------------------------------------------------===//
//
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Complete native 64-bit Nocturne C++ ABI runtime (docs/nocturne-cxx-abi.md).
// Zero Itanium ABI, zero Microsoft ABI, zero POSIX/pthread dependencies.
//
//===----------------------------------------------------------------------===//

#if defined(__nocturne__)

#ifndef _LIBCPP_ENABLE_CXX17_REMOVED_UNEXPECTED_FUNCTIONS
#  define _LIBCPP_ENABLE_CXX17_REMOVED_UNEXPECTED_FUNCTIONS
#endif

#include "nocturne_cxx_abi.h"

#include <nocturne/core/thread.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <new>
#include <typeinfo>

static_assert(sizeof(std::type_info) == sizeof(n_cxx_type_info),
              "std::type_info must match struct n_cxx_type_info layout");
static_assert(alignof(std::type_info) == alignof(n_cxx_type_info),
              "std::type_info alignment must match struct n_cxx_type_info");

namespace {

[[noreturn]] void nocturne_abort(const char *msg) noexcept {
    std::fprintf(stderr, "nocturne c++ runtime: %s\n", msg);
    std::abort();
}

// =========================================================================
// §4 RTTI — Type Equality & Inheritance Graph Traversal
// =========================================================================

inline bool n_cxx_type_equal(const n_cxx_type_info *a,
                             const n_cxx_type_info *b) noexcept {
    if (a == b)
        return true;
    if (!a || !b)
        return false;
    if (((a->flags | b->flags) & N_CXX_TYPE_INTERNAL) != 0)
        return false;
    if (a->name_hash != b->name_hash)
        return false;
    return std::strcmp(n_cxx_type_name(a), n_cxx_type_name(b)) == 0;
}

inline const void *compute_base_ptr(const void *cur_ptr,
                                    const n_cxx_base_info *base) noexcept {
    const auto *cur_bytes = static_cast<const uint8_t *>(cur_ptr);
    if ((base->flags & N_CXX_BASE_VIRTUAL) != 0) {
        const auto *vptr = *reinterpret_cast<const int64_t *const *>(cur_ptr);
        const int64_t vbase_offset = *reinterpret_cast<const int64_t *>(
            reinterpret_cast<const uint8_t *>(vptr) + base->offset);
        return cur_bytes + vbase_offset;
    }
    return cur_bytes + base->offset;
}

struct public_base_search {
    const n_cxx_type_info *target_ti;
    bool                   have_object;
    bool                   is_diamond;

    // Result state
    bool                   found;
    bool                   found_public;
    bool                   ambiguous;
    const void            *found_ptr;        // Valid when have_object == true
    const n_cxx_type_info *found_vbase_root; // Valid when have_object == false
    int64_t                found_static_off; // Valid when have_object == false
};

void find_public_base_dfs(const n_cxx_class_type_info *cls,
                          const void *obj_ptr,
                          const n_cxx_type_info *vbase_root,
                          int64_t static_off,
                          bool path_public,
                          public_base_search &st) noexcept {
    if (st.ambiguous)
        return;

    if (n_cxx_type_equal(&cls->head, st.target_ti)) {
        if (!st.found) {
            st.found            = true;
            st.found_public     = path_public;
            st.found_ptr        = obj_ptr;
            st.found_vbase_root = vbase_root;
            st.found_static_off = static_off;
        } else {
            bool same_subobject = false;
            if (st.have_object) {
                same_subobject = (st.found_ptr == obj_ptr);
            } else {
                const bool same_root =
                    (st.found_vbase_root == nullptr && vbase_root == nullptr) ||
                    (st.found_vbase_root != nullptr && vbase_root != nullptr &&
                     n_cxx_type_equal(st.found_vbase_root, vbase_root));
                same_subobject = same_root && (st.found_static_off == static_off);
            }
            if (same_subobject) {
                if (path_public)
                    st.found_public = true;
            } else {
                st.ambiguous = true;
            }
        }
        return;
    }

    const n_cxx_base_info *bases = n_cxx_class_bases(cls);
    if (!bases)
        return;

    for (uint64_t i = 0; i < cls->base_count; ++i) {
        const n_cxx_base_info *base    = &bases[i];
        const n_cxx_type_info *base_ti = n_cxx_base_type(base);
        if (!base_ti || base_ti->kind != N_CXX_TYPE_CLASS)
            continue;

        const auto *base_cls =
            reinterpret_cast<const n_cxx_class_type_info *>(base_ti);
        const bool next_public =
            path_public && ((base->flags & N_CXX_BASE_PUBLIC) != 0);

        if (st.have_object) {
            const void *base_ptr = compute_base_ptr(obj_ptr, base);
            find_public_base_dfs(base_cls, base_ptr, nullptr, 0, next_public, st);
        } else if ((base->flags & N_CXX_BASE_VIRTUAL) != 0) {
            find_public_base_dfs(base_cls, nullptr, base_ti, 0, next_public, st);
        } else {
            find_public_base_dfs(base_cls, nullptr, vbase_root,
                                 static_off + base->offset, next_public, st);
        }

        if (st.ambiguous)
            return;
        if (!st.is_diamond && st.found)
            return;
    }
}

bool find_public_base(const n_cxx_class_type_info *derived_cls,
                      const void *derived_ptr,
                      const n_cxx_type_info *target_ti,
                      bool have_object,
                      void *&out_ptr) noexcept {
    public_base_search st{};
    st.target_ti   = target_ti;
    st.have_object = have_object;
    st.is_diamond  = (derived_cls->head.flags & N_CXX_TYPE_DIAMOND) != 0;

    find_public_base_dfs(derived_cls, derived_ptr, nullptr, 0, true, st);

    if (st.found && st.found_public && !st.ambiguous) {
        out_ptr = have_object ? const_cast<void *>(st.found_ptr) : nullptr;
        return true;
    }
    return false;
}

// Check whether exact subobject (target_ti, target_ptr) exists inside (cls, obj_ptr),
// tracking both existence (found_any) and public accessibility (found_public).
void has_subobject_dfs(const n_cxx_class_type_info *cls,
                       const void *obj_ptr,
                       const n_cxx_type_info *target_ti,
                       const void *target_ptr,
                       bool path_public,
                       bool &found_any,
                       bool &found_public) noexcept {
    if (found_public)
        return;

    if (obj_ptr == target_ptr && n_cxx_type_equal(&cls->head, target_ti)) {
        found_any = true;
        if (path_public)
            found_public = true;
        return;
    }

    const n_cxx_base_info *bases = n_cxx_class_bases(cls);
    if (!bases)
        return;

    for (uint64_t i = 0; i < cls->base_count; ++i) {
        const n_cxx_base_info *base    = &bases[i];
        const n_cxx_type_info *base_ti = n_cxx_base_type(base);
        if (!base_ti || base_ti->kind != N_CXX_TYPE_CLASS)
            continue;

        const auto *base_cls =
            reinterpret_cast<const n_cxx_class_type_info *>(base_ti);
        const void *base_ptr = compute_base_ptr(obj_ptr, base);
        const bool next_public =
            path_public && ((base->flags & N_CXX_BASE_PUBLIC) != 0);

        has_subobject_dfs(base_cls, base_ptr, target_ti, target_ptr,
                          next_public, found_any, found_public);
        if (found_public)
            return;
    }
}

struct dynamic_cast_walk {
    const void            *sub;
    const n_cxx_type_info *src;
    const n_cxx_type_info *dst;

    // [expr.dynamic.cast] (8.1) Downcast state
    const void *downcast_dst;
    bool        downcast_public;
    bool        downcast_ambiguous;

    // [expr.dynamic.cast] (8.2) Crosscast state
    bool        src_public_in_m;
    const void *m_dst_ptr;
    bool        m_dst_public;
    bool        m_dst_ambiguous;
};

void dynamic_cast_dfs(const n_cxx_class_type_info *cls,
                      const void *obj_ptr,
                      bool path_public_from_m,
                      dynamic_cast_walk &w) noexcept {
    if (obj_ptr == w.sub && n_cxx_type_equal(&cls->head, w.src)) {
        if (path_public_from_m)
            w.src_public_in_m = true;
    }

    if (n_cxx_type_equal(&cls->head, w.dst)) {
        // Record dst subobject of most-derived M for (8.2) crosscast.
        if (w.m_dst_ptr == nullptr) {
            w.m_dst_ptr    = obj_ptr;
            w.m_dst_public = path_public_from_m;
        } else if (w.m_dst_ptr == obj_ptr) {
            if (path_public_from_m)
                w.m_dst_public = true;
        } else {
            w.m_dst_ambiguous = true;
        }

        // Check if this dst subobject derives from (src, sub) for (8.1) downcast.
        if (!w.downcast_ambiguous && w.downcast_dst != obj_ptr) {
            bool found_any    = false;
            bool found_public = false;
            has_subobject_dfs(cls, obj_ptr, w.src, w.sub, true,
                              found_any, found_public);
            if (found_any) {
                if (w.downcast_dst == nullptr) {
                    w.downcast_dst    = obj_ptr;
                    w.downcast_public = found_public;
                } else {
                    w.downcast_ambiguous = true;
                }
            }
        }
    }

    const n_cxx_base_info *bases = n_cxx_class_bases(cls);
    if (!bases)
        return;

    for (uint64_t i = 0; i < cls->base_count; ++i) {
        const n_cxx_base_info *base    = &bases[i];
        const n_cxx_type_info *base_ti = n_cxx_base_type(base);
        if (!base_ti || base_ti->kind != N_CXX_TYPE_CLASS)
            continue;

        const auto *base_cls =
            reinterpret_cast<const n_cxx_class_type_info *>(base_ti);
        const void *base_ptr = compute_base_ptr(obj_ptr, base);
        const bool next_public =
            path_public_from_m && ((base->flags & N_CXX_BASE_PUBLIC) != 0);

        dynamic_cast_dfs(base_cls, base_ptr, next_public, w);
    }
}

// =========================================================================
// §7 Exception Type Matching ([except.handle] & [conv.qual])
// =========================================================================

constexpr uint64_t kQualNoRemoveMask =
    N_CXX_TYPE_CONST | N_CXX_TYPE_VOLATILE | N_CXX_TYPE_RESTRICT;
constexpr uint64_t kQualNoAddMask = N_CXX_TYPE_NOEXCEPT;

inline const n_cxx_type_info *void_type_info() noexcept {
    return reinterpret_cast<const n_cxx_type_info *>(&typeid(void));
}

inline const n_cxx_type_info *nullptr_type_info() noexcept {
    return reinterpret_cast<const n_cxx_type_info *>(&typeid(std::nullptr_t));
}

bool can_catch_nested(const n_cxx_type_info *catch_ti,
                      const n_cxx_type_info *thrown_ti) noexcept {
    if (!catch_ti || !thrown_ti)
        return false;

    if (catch_ti->kind == N_CXX_TYPE_POINTER) {
        if (thrown_ti->kind != N_CXX_TYPE_POINTER)
            return false;
        const auto *cp = reinterpret_cast<const n_cxx_pointer_type_info *>(catch_ti);
        const auto *tp = reinterpret_cast<const n_cxx_pointer_type_info *>(thrown_ti);

        if ((tp->head.flags & ~cp->head.flags & kQualNoRemoveMask) != 0)
            return false;
        if ((cp->head.flags & ~tp->head.flags & kQualNoAddMask) != 0)
            return false;

        const n_cxx_type_info *c_pointee = n_cxx_pointer_pointee(cp);
        const n_cxx_type_info *t_pointee = n_cxx_pointer_pointee(tp);
        if (n_cxx_type_equal(c_pointee, t_pointee))
            return true;

        // Deeper qualification differences require const at this level.
        if ((cp->head.flags & N_CXX_TYPE_CONST) == 0)
            return false;
        return can_catch_nested(c_pointee, t_pointee);
    }

    if (catch_ti->kind == N_CXX_TYPE_MEMBER_PTR) {
        if (thrown_ti->kind != N_CXX_TYPE_MEMBER_PTR)
            return false;
        const auto *cm = reinterpret_cast<const n_cxx_member_ptr_type_info *>(catch_ti);
        const auto *tm = reinterpret_cast<const n_cxx_member_ptr_type_info *>(thrown_ti);

        if ((tm->head.flags & ~cm->head.flags & kQualNoRemoveMask) != 0)
            return false;
        if ((cm->head.flags & ~tm->head.flags & kQualNoAddMask) != 0)
            return false;
        if (!n_cxx_type_equal(n_cxx_member_ptr_class(cm),
                              n_cxx_member_ptr_class(tm)))
            return false;

        const n_cxx_type_info *c_pointee = n_cxx_member_ptr_pointee(cm);
        const n_cxx_type_info *t_pointee = n_cxx_member_ptr_pointee(tm);
        if (n_cxx_type_equal(c_pointee, t_pointee))
            return true;

        if ((cm->head.flags & N_CXX_TYPE_CONST) == 0)
            return false;
        return can_catch_nested(c_pointee, t_pointee);
    }

    return false;
}

bool can_catch(const n_cxx_type_info *catch_ti,
               const n_cxx_type_info *thrown_ti,
               void *&adjusted_ptr) noexcept {
    if (!catch_ti)
        return true; // catch (...)
    if (!thrown_ti)
        return false;

    // 1. Catching a pointer type (catch (T*))
    if (catch_ti->kind == N_CXX_TYPE_POINTER) {
        // [except.handle] bullet 4: std::nullptr_t converts to any pointer type.
        if (n_cxx_type_equal(thrown_ti, nullptr_type_info())) {
            adjusted_ptr = nullptr;
            return true;
        }

        // Exact pointer type match.
        if (n_cxx_type_equal(catch_ti, thrown_ti)) {
            if (adjusted_ptr != nullptr)
                adjusted_ptr = *static_cast<void **>(adjusted_ptr);
            return true;
        }

        if (thrown_ti->kind != N_CXX_TYPE_POINTER)
            return false;

        const auto *cp = reinterpret_cast<const n_cxx_pointer_type_info *>(catch_ti);
        const auto *tp = reinterpret_cast<const n_cxx_pointer_type_info *>(thrown_ti);

        // Qualification conversion checks.
        if ((tp->head.flags & ~cp->head.flags & kQualNoRemoveMask) != 0)
            return false;
        if ((cp->head.flags & ~tp->head.flags & kQualNoAddMask) != 0)
            return false;

        void *ptr_val = adjusted_ptr ? *static_cast<void **>(adjusted_ptr) : nullptr;

        const n_cxx_type_info *c_pointee = n_cxx_pointer_pointee(cp);
        const n_cxx_type_info *t_pointee = n_cxx_pointer_pointee(tp);

        // Same pointee with allowed top-level qualification conversion.
        if (n_cxx_type_equal(c_pointee, t_pointee)) {
            adjusted_ptr = ptr_val;
            return true;
        }

        // Conversion to [cv] void* (object pointers only, not function pointers).
        if (n_cxx_type_equal(c_pointee, void_type_info())) {
            if (t_pointee && t_pointee->kind != N_CXX_TYPE_FUNCTION) {
                adjusted_ptr = ptr_val;
                return true;
            }
            return false;
        }

        // Multi-level pointer / pointer-to-member qualification conversions.
        if (c_pointee && (c_pointee->kind == N_CXX_TYPE_POINTER ||
                          c_pointee->kind == N_CXX_TYPE_MEMBER_PTR)) {
            if ((cp->head.flags & N_CXX_TYPE_CONST) == 0)
                return false;
            if (can_catch_nested(c_pointee, t_pointee)) {
                adjusted_ptr = ptr_val;
                return true;
            }
            return false;
        }

        // Derived* -> unambiguous public Base* conversion.
        if (c_pointee && t_pointee &&
            c_pointee->kind == N_CXX_TYPE_CLASS &&
            t_pointee->kind == N_CXX_TYPE_CLASS) {
            const auto *t_cls =
                reinterpret_cast<const n_cxx_class_type_info *>(t_pointee);
            void *base_ptr = nullptr;
            if (find_public_base(t_cls, ptr_val, c_pointee,
                                 /*have_object=*/(ptr_val != nullptr),
                                 base_ptr)) {
                adjusted_ptr = base_ptr;
                return true;
            }
        }

        return false;
    }

    // 2. Catching a pointer-to-member type
    if (catch_ti->kind == N_CXX_TYPE_MEMBER_PTR) {
        const auto *cm =
            reinterpret_cast<const n_cxx_member_ptr_type_info *>(catch_ti);

        // [except.handle] bullet 4: std::nullptr_t converts to any member pointer.
        if (n_cxx_type_equal(thrown_ti, nullptr_type_info())) {
            const n_cxx_type_info *c_pointee = n_cxx_member_ptr_pointee(cm);
            if (c_pointee && c_pointee->kind == N_CXX_TYPE_FUNCTION) {
                static const n_cxx_member_fn_ptr kNullMemberFn = {0, 0, 0};
                adjusted_ptr = const_cast<n_cxx_member_fn_ptr *>(&kNullMemberFn);
            } else {
                static const int64_t kNullMemberData = N_CXX_MEMBER_DATA_PTR_NULL;
                adjusted_ptr = const_cast<int64_t *>(&kNullMemberData);
            }
            return true;
        }

        if (n_cxx_type_equal(catch_ti, thrown_ti))
            return true;

        if (thrown_ti->kind != N_CXX_TYPE_MEMBER_PTR)
            return false;

        const auto *tm =
            reinterpret_cast<const n_cxx_member_ptr_type_info *>(thrown_ti);

        if ((tm->head.flags & ~cm->head.flags & kQualNoRemoveMask) != 0)
            return false;
        if ((cm->head.flags & ~tm->head.flags & kQualNoAddMask) != 0)
            return false;
        if (!n_cxx_type_equal(n_cxx_member_ptr_class(cm),
                              n_cxx_member_ptr_class(tm)))
            return false;

        const n_cxx_type_info *c_pointee = n_cxx_member_ptr_pointee(cm);
        const n_cxx_type_info *t_pointee = n_cxx_member_ptr_pointee(tm);
        if (n_cxx_type_equal(c_pointee, t_pointee))
            return true;

        if ((cm->head.flags & N_CXX_TYPE_CONST) != 0)
            return can_catch_nested(c_pointee, t_pointee);

        return false;
    }

    // 3. Exact match for non-pointer types (fundamental, enum, class, array, function)
    if (n_cxx_type_equal(catch_ti, thrown_ti))
        return true;

    // 4. Class object/reference catch: unambiguous public base upcast
    if (catch_ti->kind == N_CXX_TYPE_CLASS &&
        thrown_ti->kind == N_CXX_TYPE_CLASS) {
        const auto *thrown_cls =
            reinterpret_cast<const n_cxx_class_type_info *>(thrown_ti);
        void *base_ptr = nullptr;
        if (find_public_base(thrown_cls, adjusted_ptr, catch_ti,
                             /*have_object=*/true, base_ptr)) {
            adjusted_ptr = base_ptr;
            return true;
        }
    }

    return false;
}

// =========================================================================
// §6.1 64-bit Atomic Static Local Guard States
// =========================================================================

constexpr uint64_t kGuardUninit     = 0;
constexpr uint64_t kGuardInit       = 1;
constexpr uint64_t kGuardInProgress = 2;
constexpr uint64_t kGuardWaiting    = 3;

// =========================================================================
// §7 Exception Allocation (16-byte aligned + Lock-Free Emergency Pool)
// =========================================================================

constexpr uint64_t kEmergencySlots     = 16;
constexpr uint64_t kEmergencySlotBytes = 256;

alignas(16) uint8_t g_emergency_pool[kEmergencySlots][kEmergencySlotBytes];
uint64_t            g_emergency_used_mask = 0;

void *alloc_raw_exception(uint64_t total_bytes) noexcept {
    // Round up to 16-byte multiple for aligned_alloc(16, size).
    const uint64_t aligned_bytes = (total_bytes + 15ULL) & ~15ULL;
    void *ptr = ::aligned_alloc(16, static_cast<size_t>(aligned_bytes));
    if (ptr != nullptr) {
        std::memset(ptr, 0, static_cast<size_t>(aligned_bytes));
        return ptr;
    }

    // Emergency pool fallback so OOM exceptions (e.g., std::bad_alloc) can still be thrown.
    if (aligned_bytes <= kEmergencySlotBytes) {
        uint64_t mask = __atomic_load_n(&g_emergency_used_mask, __ATOMIC_ACQUIRE);
        for (;;) {
            uint64_t slot = kEmergencySlots;
            for (uint64_t i = 0; i < kEmergencySlots; ++i) {
                if ((mask & (1ULL << i)) == 0) {
                    slot = i;
                    break;
                }
            }
            if (slot == kEmergencySlots)
                break;
            const uint64_t desired = mask | (1ULL << slot);
            if (__atomic_compare_exchange_n(&g_emergency_used_mask, &mask, desired,
                                            false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
                void *slot_ptr = g_emergency_pool[slot];
                std::memset(slot_ptr, 0, static_cast<size_t>(kEmergencySlotBytes));
                return slot_ptr;
            }
        }
    }

    return nullptr;
}

void free_raw_exception(void *raw) noexcept {
    if (!raw)
        return;
    const auto addr = reinterpret_cast<uintptr_t>(raw);
    const auto base = reinterpret_cast<uintptr_t>(&g_emergency_pool[0][0]);
    const auto end  = base + sizeof(g_emergency_pool);
    if (addr >= base && addr < end) {
        const uint64_t slot = static_cast<uint64_t>(addr - base) / kEmergencySlotBytes;
        __atomic_fetch_and(&g_emergency_used_mask, ~(1ULL << slot), __ATOMIC_RELEASE);
        return;
    }
    ::free(raw);
}

// =========================================================================
// §7 Thread-Local Exception State & Header Helpers
// =========================================================================

struct n_cxx_eh_globals {
    n_cxx_exception_header *caught_exceptions;
    n_unwind_exception     *foreign_exception;
    uint64_t                uncaught_exceptions;
    uint64_t                native_depth;
    uint64_t                foreign_depth;
    uint64_t                foreign_rethrown;
};

thread_local n_cxx_eh_globals g_eh_globals = {nullptr, nullptr, 0, 0, 0, 0};

inline bool top_is_foreign() noexcept {
    return g_eh_globals.foreign_exception != nullptr &&
           g_eh_globals.native_depth == g_eh_globals.foreign_depth;
}

inline bool is_native_exception(const n_unwind_exception *ex) noexcept {
    return ex != nullptr && ex->language == N_CXX_EXCEPTION_LANGUAGE;
}

inline n_cxx_exception_header *hdr_from_obj(void *obj) noexcept {
    return static_cast<n_cxx_exception_header *>(obj) - 1;
}

inline void *obj_from_hdr(n_cxx_exception_header *hdr) noexcept {
    return static_cast<void *>(hdr + 1);
}

inline n_cxx_exception_header *hdr_from_unwind(n_unwind_exception *ex) noexcept {
    return reinterpret_cast<n_cxx_exception_header *>(
        reinterpret_cast<uint8_t *>(ex) - offsetof(n_cxx_exception_header, unwind));
}

inline void *thrown_object_of(n_cxx_exception_header *hdr) noexcept {
    if (hdr->kind == N_CXX_EXCEPTION_DEPENDENT)
        return hdr->primary_object;
    return obj_from_hdr(hdr);
}

void primary_exception_discard(n_unwind_exception *ex) noexcept {
    n_cxx_exception_header *hdr = hdr_from_unwind(ex);
    n_cxx_dec_exception_refcount(obj_from_hdr(hdr));
}

void dependent_exception_discard(n_unwind_exception *ex) noexcept {
    n_cxx_exception_header *dep = hdr_from_unwind(ex);
    void *primary = dep->primary_object;
    free_raw_exception(dep);
    n_cxx_dec_exception_refcount(primary);
}

// =========================================================================
// Global Terminate / Unexpected / New Handlers
// =========================================================================

[[noreturn]] void default_terminate_handler() {
    if (top_is_foreign()) {
        std::fprintf(stderr,
                     "nocturne c++: terminating due to uncaught foreign exception\n");
        std::abort();
    }
    if (n_cxx_exception_header *hdr = g_eh_globals.caught_exceptions) {
        const char *tname = hdr->type ? n_cxx_type_name(hdr->type) : "<unknown>";
        void *obj = thrown_object_of(hdr);
        if (hdr->type && obj) {
            const auto *std_ex_ti =
                reinterpret_cast<const n_cxx_type_info *>(&typeid(std::exception));
            void *adj = obj;
            if (can_catch(std_ex_ti, hdr->type, adj) && adj != nullptr) {
                const auto *e = static_cast<const std::exception *>(adj);
                std::fprintf(stderr,
                             "nocturne c++: terminating due to uncaught exception of type %s: %s\n",
                             tname, e->what());
                std::abort();
            }
        }
        std::fprintf(stderr,
                     "nocturne c++: terminating due to uncaught exception of type %s\n",
                     tname);
        std::abort();
    }
    std::fprintf(stderr, "nocturne c++: terminating\n");
    std::abort();
}

[[noreturn]] void default_unexpected_handler() {
    std::terminate();
}

constinit std::terminate_handler  g_terminate_handler  = default_terminate_handler;
constinit std::unexpected_handler g_unexpected_handler = default_unexpected_handler;
constinit std::new_handler        g_new_handler        = nullptr;

[[noreturn]] void invoke_terminate_handler(std::terminate_handler fn) noexcept {
    if (!fn)
        fn = default_terminate_handler;
#if defined(__cpp_exceptions)
    try {
        fn();
        nocturne_abort("terminate_handler unexpectedly returned");
    } catch (...) {
        nocturne_abort("terminate_handler unexpectedly threw an exception");
    }
#else
    fn();
    nocturne_abort("terminate_handler unexpectedly returned");
#endif
}

} // namespace

// =========================================================================
// Standard Library Handlers & Typeinfo Exception Classes (namespace std)
// =========================================================================

namespace std {

terminate_handler get_terminate() noexcept {
    return __atomic_load_n(&g_terminate_handler, __ATOMIC_ACQUIRE);
}

terminate_handler set_terminate(terminate_handler func) noexcept {
    if (!func)
        func = default_terminate_handler;
    return __atomic_exchange_n(&g_terminate_handler, func, __ATOMIC_ACQ_REL);
}

[[noreturn]] void terminate() noexcept {
    if (!top_is_foreign()) {
        if (n_cxx_exception_header *hdr = g_eh_globals.caught_exceptions) {
            if (hdr->terminate_handler != nullptr)
                invoke_terminate_handler(hdr->terminate_handler);
        }
    }
    invoke_terminate_handler(get_terminate());
}

unexpected_handler get_unexpected() noexcept {
    return __atomic_load_n(&g_unexpected_handler, __ATOMIC_ACQUIRE);
}

unexpected_handler set_unexpected(unexpected_handler func) noexcept {
    if (!func)
        func = default_unexpected_handler;
    return __atomic_exchange_n(&g_unexpected_handler, func, __ATOMIC_ACQ_REL);
}

[[noreturn]] void unexpected() {
    unexpected_handler fn = get_unexpected();
    if (!fn)
        fn = default_unexpected_handler;
    fn();
    nocturne_abort("unexpected_handler unexpectedly returned");
}

new_handler get_new_handler() noexcept {
    return __atomic_load_n(&g_new_handler, __ATOMIC_ACQUIRE);
}

new_handler set_new_handler(new_handler handler) noexcept {
    return __atomic_exchange_n(&g_new_handler, handler, __ATOMIC_ACQ_REL);
}

bad_cast::bad_cast() noexcept {}
bad_cast::~bad_cast() noexcept {}
const char *bad_cast::what() const noexcept { return "std::bad_cast"; }

bad_typeid::bad_typeid() noexcept {}
bad_typeid::~bad_typeid() noexcept {}
const char *bad_typeid::what() const noexcept { return "std::bad_typeid"; }

} // namespace std

// =========================================================================
// §7 Exported Nocturne C++ ABI Runtime Functions (extern "C")
// =========================================================================

extern "C" {

N_CXX_ABI_VIS void *n_cxx_alloc_exception(uint64_t bytes) {
    if (bytes > UINT64_MAX - sizeof(n_cxx_exception_header) - 16ULL)
        n_cxx_terminate();
    const uint64_t total = sizeof(n_cxx_exception_header) + bytes;
    void *raw = alloc_raw_exception(total);
    if (!raw)
        n_cxx_terminate();
    auto *hdr = static_cast<n_cxx_exception_header *>(raw);
    return obj_from_hdr(hdr);
}

N_CXX_ABI_VIS void n_cxx_free_exception(void *obj) {
    if (!obj)
        return;
    free_raw_exception(hdr_from_obj(obj));
}

N_CXX_ABI_VIS n_cxx_exception_header *
n_cxx_init_primary_exception(void *obj,
                             const n_cxx_type_info *type,
                             void (*dtor)(void *)) {
    n_cxx_exception_header *hdr = hdr_from_obj(obj);
    hdr->ref_count          = 0;
    hdr->handler_count      = 0;
    hdr->type               = type;
    hdr->dtor               = dtor;
    hdr->adjusted_ptr       = obj;
    hdr->next_caught        = nullptr;
    hdr->terminate_handler  = std::get_terminate();
    hdr->unexpected_handler = std::get_unexpected();
    hdr->kind               = N_CXX_EXCEPTION_PRIMARY;
    hdr->primary_object     = obj;
    hdr->unwind.language    = N_CXX_EXCEPTION_LANGUAGE;
    hdr->unwind.discard     = primary_exception_discard;
    hdr->unwind.target      = 0;
    hdr->unwind.reserved    = 0;
    return hdr;
}

N_CXX_ABI_VIS [[noreturn]] void n_cxx_throw(void *obj,
                                            const n_cxx_type_info *type,
                                            void (*dtor)(void *)) {
    if (!obj)
        n_cxx_terminate();

    n_cxx_exception_header *hdr = n_cxx_init_primary_exception(obj, type, dtor);
    hdr->ref_count = 1;
    g_eh_globals.uncaught_exceptions += 1;

    n_unwind_raise(&hdr->unwind);

    // n_unwind_raise only returns when no handler matches or unwinding fails.
    (void)n_cxx_begin_catch(&hdr->unwind);
    invoke_terminate_handler(hdr->terminate_handler);
}

N_CXX_ABI_VIS [[noreturn]] void n_cxx_rethrow(void) {
    if (top_is_foreign()) {
        n_unwind_exception *foreign    = g_eh_globals.foreign_exception;
        g_eh_globals.foreign_rethrown  = 1;

        n_unwind_raise(foreign);

        g_eh_globals.foreign_rethrown = 0;
        n_cxx_terminate();
    }

    n_cxx_exception_header *hdr = g_eh_globals.caught_exceptions;
    if (hdr != nullptr) {
        // Flip handler_count negative to signal active rethrow to n_cxx_end_catch.
        hdr->handler_count = -hdr->handler_count;
        hdr->adjusted_ptr  = thrown_object_of(hdr);
        g_eh_globals.uncaught_exceptions += 1;

        n_unwind_raise(&hdr->unwind);

        (void)n_cxx_begin_catch(&hdr->unwind);
        invoke_terminate_handler(hdr->terminate_handler);
    }

    // `throw;` called with no active caught exception.
    n_cxx_terminate();
}

N_CXX_ABI_VIS void *n_cxx_begin_catch(n_unwind_exception *ex) {
    if (is_native_exception(ex)) {
        n_cxx_exception_header *hdr = hdr_from_unwind(ex);

        if (hdr->handler_count < 0)
            hdr->handler_count = -hdr->handler_count + 1;
        else
            hdr->handler_count += 1;

        if (hdr != g_eh_globals.caught_exceptions) {
            hdr->next_caught               = g_eh_globals.caught_exceptions;
            g_eh_globals.caught_exceptions = hdr;
        }

        g_eh_globals.native_depth += 1;
        if (g_eh_globals.uncaught_exceptions > 0)
            g_eh_globals.uncaught_exceptions -= 1;

        return hdr->adjusted_ptr;
    }

    // Foreign exception (e.g. Rust panic caught via catch (...)).
    if (g_eh_globals.foreign_exception != nullptr)
        n_cxx_terminate();
    g_eh_globals.foreign_exception = ex;
    g_eh_globals.foreign_depth     = g_eh_globals.native_depth;
    g_eh_globals.foreign_rethrown  = 0;
    return ex ? static_cast<void *>(ex + 1) : nullptr;
}

N_CXX_ABI_VIS void n_cxx_end_catch(void) {
    if (top_is_foreign()) {
        n_unwind_exception *foreign = g_eh_globals.foreign_exception;
        const bool was_rethrown     = (g_eh_globals.foreign_rethrown != 0);
        g_eh_globals.foreign_exception = nullptr;
        g_eh_globals.foreign_depth     = 0;
        g_eh_globals.foreign_rethrown  = 0;
        if (!was_rethrown && foreign->discard != nullptr)
            foreign->discard(foreign);
        return;
    }

    n_cxx_exception_header *hdr = g_eh_globals.caught_exceptions;
    if (hdr != nullptr) {
        if (g_eh_globals.native_depth > 0)
            g_eh_globals.native_depth -= 1;

        if (hdr->handler_count < 0) {
            // Exception is being rethrown; pop when last nested handler exits, do not destroy.
            hdr->handler_count += 1;
            if (hdr->handler_count == 0) {
                g_eh_globals.caught_exceptions = hdr->next_caught;
                hdr->next_caught               = nullptr;
            }
        } else {
            hdr->handler_count -= 1;
            if (hdr->handler_count == 0) {
                g_eh_globals.caught_exceptions = hdr->next_caught;
                hdr->next_caught               = nullptr;

                if (hdr->kind == N_CXX_EXCEPTION_DEPENDENT) {
                    void *primary = hdr->primary_object;
                    free_raw_exception(hdr);
                    n_cxx_dec_exception_refcount(primary);
                } else {
                    n_cxx_dec_exception_refcount(obj_from_hdr(hdr));
                }
            }
        }
    }
}

N_CXX_ABI_VIS void *n_cxx_get_exception_ptr(n_unwind_exception *ex) {
    if (!is_native_exception(ex))
        return ex ? static_cast<void *>(ex + 1) : nullptr;
    return hdr_from_unwind(ex)->adjusted_ptr;
}

N_CXX_ABI_VIS uint64_t n_cxx_unwind_match(n_unwind_exception *ex,
                                          const void *type) {
    if (!is_native_exception(ex))
        return 0;

    n_cxx_exception_header *hdr = hdr_from_unwind(ex);
    void *obj = thrown_object_of(hdr);
    if (!obj || !hdr->type)
        n_cxx_terminate();

    const auto *catch_ti = static_cast<const n_cxx_type_info *>(type);
    if (!catch_ti) {
        hdr->adjusted_ptr = obj;
        return 1;
    }

    void *adjusted = obj;
    if (!can_catch(catch_ti, hdr->type, adjusted))
        return 0;

    hdr->adjusted_ptr = adjusted;
    return 1;
}

N_CXX_ABI_VIS [[noreturn]] void n_cxx_terminate(void) {
    std::terminate();
}

N_CXX_ABI_VIS [[noreturn]] void n_cxx_pure_virtual(void) {
    nocturne_abort("pure virtual function called");
}

N_CXX_ABI_VIS [[noreturn]] void n_cxx_deleted_virtual(void) {
    nocturne_abort("deleted virtual function called");
}

N_CXX_ABI_VIS [[noreturn]] void n_cxx_bad_cast(void) {
#if defined(__cpp_exceptions)
    throw std::bad_cast();
#else
    n_cxx_terminate();
#endif
}

N_CXX_ABI_VIS [[noreturn]] void n_cxx_bad_typeid(void) {
#if defined(__cpp_exceptions)
    throw std::bad_typeid();
#else
    n_cxx_terminate();
#endif
}

N_CXX_ABI_VIS [[noreturn]] void n_cxx_bad_array_new_length(void) {
#if defined(__cpp_exceptions)
    throw std::bad_array_new_length();
#else
    n_cxx_terminate();
#endif
}

N_CXX_ABI_VIS void *n_cxx_dynamic_cast(const void *sub,
                                       const n_cxx_type_info *src,
                                       const n_cxx_type_info *dst,
                                       int64_t src2dst_hint) {
    if (!sub || !src || !dst)
        return nullptr;
    if (src->kind != N_CXX_TYPE_CLASS || dst->kind != N_CXX_TYPE_CLASS)
        return nullptr;
    if (n_cxx_type_equal(src, dst))
        return const_cast<void *>(sub);

    // Nocturne 64-bit self-relative vtable layout (docs/nocturne-cxx-abi.md §3):
    //   vptr[-2] = offset_to_top (int64_t)
    //   vptr[-1] = RTTI self-relative offset from vptr (int64_t, 0 if disabled)
    const auto *vptr = *reinterpret_cast<const int64_t *const *>(sub);
    const int64_t offset_to_top = vptr[-2];
    const int64_t rtti_rel      = vptr[-1];
    if (rtti_rel == 0)
        return nullptr;

    const auto *most_derived_ptr =
        static_cast<const uint8_t *>(sub) + offset_to_top;
    const auto *most_derived_ti = reinterpret_cast<const n_cxx_type_info *>(
        reinterpret_cast<const uint8_t *>(vptr) + rtti_rel);
    if (most_derived_ti->kind != N_CXX_TYPE_CLASS)
        return nullptr;

    const auto *most_derived_cls =
        reinterpret_cast<const n_cxx_class_type_info *>(most_derived_ti);

    // Fast path: casting directly to the most-derived type.
    if (n_cxx_type_equal(most_derived_ti, dst)) {
        if (src2dst_hint >= 0) {
            // Unique public non-virtual base of dst at offset src2dst_hint.
            return (offset_to_top == -src2dst_hint)
                       ? const_cast<uint8_t *>(most_derived_ptr)
                       : nullptr;
        }
        if (src2dst_hint == -2) {
            // src is not a public base of dst.
            return nullptr;
        }
        bool found_any    = false;
        bool found_public = false;
        has_subobject_dfs(most_derived_cls, most_derived_ptr, src, sub, true,
                          found_any, found_public);
        return found_public ? const_cast<uint8_t *>(most_derived_ptr) : nullptr;
    }

    // General runtime check ([expr.dynamic.cast] 8.1 downcast + 8.2 crosscast).
    dynamic_cast_walk w{};
    w.sub = sub;
    w.src = src;
    w.dst = dst;

    dynamic_cast_dfs(most_derived_cls, most_derived_ptr, true, w);

    // (8.1) Downcast: sub is a public base of a unique dst subobject derived from sub.
    if (w.downcast_dst != nullptr && !w.downcast_ambiguous && w.downcast_public)
        return const_cast<void *>(w.downcast_dst);

    // (8.2) Crosscast: sub is a public base of M, and M has an unambiguous public base dst.
    if (w.src_public_in_m && w.m_dst_ptr != nullptr &&
        w.m_dst_public && !w.m_dst_ambiguous)
        return const_cast<void *>(w.m_dst_ptr);

    // Direct upcast fallback ([expr.dynamic.cast] 5) if invoked dynamically.
    const auto *src_cls = reinterpret_cast<const n_cxx_class_type_info *>(src);
    void *upcast_ptr = nullptr;
    if (find_public_base(src_cls, sub, dst, /*have_object=*/true, upcast_ptr))
        return upcast_ptr;

    return nullptr;
}

N_CXX_ABI_VIS uint64_t n_cxx_guard_acquire(uint64_t *guard) {
    uint64_t state = __atomic_load_n(guard, __ATOMIC_ACQUIRE);
    for (;;) {
        if (state == kGuardInit)
            return 0;

        if (state == kGuardUninit) {
            uint64_t expected = kGuardUninit;
            if (__atomic_compare_exchange_n(guard, &expected, kGuardInProgress,
                                            false, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE))
                return 1;
            state = expected;
            continue;
        }

        if (state == kGuardInProgress) {
            uint64_t expected = kGuardInProgress;
            if (!__atomic_compare_exchange_n(guard, &expected, kGuardWaiting,
                                             false, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE)) {
                state = expected;
                continue;
            }
            state = kGuardWaiting;
        }

        n_wait_on_address64(reinterpret_cast<size_t>(guard),
                            kGuardWaiting,
                            N_CLOCK_NEVER);
        state = __atomic_load_n(guard, __ATOMIC_ACQUIRE);
    }
}

N_CXX_ABI_VIS void n_cxx_guard_release(uint64_t *guard) {
    const uint64_t prev = __atomic_exchange_n(guard, kGuardInit, __ATOMIC_RELEASE);
    if (prev == kGuardWaiting)
        n_wake_address(reinterpret_cast<size_t>(guard), 0);
}

N_CXX_ABI_VIS void n_cxx_guard_abort(uint64_t *guard) {
    const uint64_t prev = __atomic_exchange_n(guard, kGuardUninit, __ATOMIC_RELEASE);
    if (prev == kGuardWaiting)
        n_wake_address(reinterpret_cast<size_t>(guard), 0);
}

// =========================================================================
// Supporting Native Runtime Helpers (std::exception_ptr & uncaught_exceptions)
// =========================================================================

N_CXX_ABI_VIS uint64_t n_cxx_uncaught_exceptions(void) {
    return g_eh_globals.uncaught_exceptions;
}

N_CXX_ABI_VIS const n_cxx_type_info *n_cxx_current_exception_type(void) {
    if (top_is_foreign())
        return nullptr;
    n_cxx_exception_header *hdr = g_eh_globals.caught_exceptions;
    return hdr ? hdr->type : nullptr;
}

N_CXX_ABI_VIS void n_cxx_inc_exception_refcount(void *obj) {
    if (!obj)
        return;
    n_cxx_exception_header *hdr = hdr_from_obj(obj);
    __atomic_fetch_add(&hdr->ref_count, 1ULL, __ATOMIC_ACQ_REL);
}

N_CXX_ABI_VIS void n_cxx_dec_exception_refcount(void *obj) {
    if (!obj)
        return;
    n_cxx_exception_header *hdr = hdr_from_obj(obj);
    if (__atomic_sub_fetch(&hdr->ref_count, 1ULL, __ATOMIC_ACQ_REL) == 0) {
        if (hdr->dtor != nullptr)
            hdr->dtor(obj);
        n_cxx_free_exception(obj);
    }
}

N_CXX_ABI_VIS void *n_cxx_current_primary_exception(void) {
    if (top_is_foreign())
        return nullptr;
    n_cxx_exception_header *hdr = g_eh_globals.caught_exceptions;
    if (!hdr)
        return nullptr;
    void *primary = thrown_object_of(hdr);
    n_cxx_inc_exception_refcount(primary);
    return primary;
}

N_CXX_ABI_VIS void n_cxx_rethrow_primary_exception(void *obj) {
    if (!obj)
        return;

    n_cxx_exception_header *primary_hdr = hdr_from_obj(obj);
    void *raw = alloc_raw_exception(sizeof(n_cxx_exception_header));
    if (!raw)
        n_cxx_terminate();

    auto *dep = static_cast<n_cxx_exception_header *>(raw);
    n_cxx_inc_exception_refcount(obj);

    dep->ref_count          = 0;
    dep->handler_count      = 0;
    dep->type               = primary_hdr->type;
    dep->dtor               = nullptr;
    dep->adjusted_ptr       = obj;
    dep->next_caught        = nullptr;
    dep->terminate_handler  = std::get_terminate();
    dep->unexpected_handler = std::get_unexpected();
    dep->kind               = N_CXX_EXCEPTION_DEPENDENT;
    dep->primary_object     = obj;
    dep->unwind.language    = N_CXX_EXCEPTION_LANGUAGE;
    dep->unwind.discard     = dependent_exception_discard;
    dep->unwind.target      = 0;
    dep->unwind.reserved    = 0;

    g_eh_globals.uncaught_exceptions += 1;

    n_unwind_raise(&dep->unwind);

    (void)n_cxx_begin_catch(&dep->unwind);
}

} // extern "C"

#endif // defined(__nocturne__)
