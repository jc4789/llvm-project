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

static_assert(sizeof(std::type_info) == sizeof(n_cxx_type),
              "std::type_info must match struct n_cxx_type layout");
static_assert(alignof(std::type_info) == alignof(n_cxx_type),
              "std::type_info alignment must match struct n_cxx_type");

namespace {

[[noreturn]] void nocturne_abort(const char *msg) noexcept {
    std::fprintf(stderr, "nocturne c++ runtime: %s\n", msg);
    std::abort();
}

// =========================================================================
// §4 RTTI — Type Equality & Inheritance Graph Traversal
// =========================================================================

inline bool n_cxx_type_equal(const n_cxx_type *a,
                             const n_cxx_type *b) noexcept {
    if (a == b)
        return true;
    if (!a || !b)
        return false;
    if (((a->flags | b->flags) & N_CXX_TYPE_INTERNAL) != 0)
        return false;
    if (a->name_hash != b->name_hash || a->name_bytes != b->name_bytes)
        return false;
    if (a->name_bytes == 0)
        return true;
    return std::memcmp(n_cxx_type_name(a), n_cxx_type_name(b),
                       static_cast<size_t>(a->name_bytes)) == 0;
}

inline const void *compute_base_ptr(const void *cur_ptr,
                                    const n_cxx_base_entry *base) noexcept {
    const auto *cur_bytes = static_cast<const uint8_t *>(cur_ptr);
    if ((base->flags & N_CXX_BASE_VIRTUAL) != 0) {
        // Inline 1-load vptr-centered layout (§3, §4):
        //   vptr = *(const int64_t *const *)cur_ptr
        //   offset = *(const int64_t *)((const uint8_t *)vptr + base->location)
        const int64_t *vptr =
            *reinterpret_cast<const int64_t *const *>(cur_ptr);
        if (!vptr || base->location > -24 || (base->location & 7) != 0)
            return nullptr;
        const int64_t vbase_offset =
            n_cxx_vptr_vbase_offset(vptr, base->location);
        return cur_bytes + vbase_offset;
    }
    return cur_bytes + base->location;
}

struct public_base_search {
    const n_cxx_type *target_ti;
    bool              have_object;
    bool              is_diamond;

    // Result state
    bool              found;
    bool              found_public;
    bool              ambiguous;
    const void       *found_ptr;        // Valid when have_object == true
    const n_cxx_type *found_vbase_root; // Valid when have_object == false
    int64_t           found_static_off; // Valid when have_object == false
};

void find_public_base_dfs(const n_cxx_record_type *rec,
                          const void *obj_ptr,
                          const n_cxx_type *vbase_root,
                          int64_t static_off,
                          bool path_public,
                          public_base_search &st) noexcept {
    if (st.ambiguous)
        return;

    if (n_cxx_type_equal(&rec->head, st.target_ti)) {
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

    const n_cxx_base_entry *bases = n_cxx_record_bases(rec);
    if (!bases)
        return;

    for (uint64_t i = 0; i < rec->base_count; ++i) {
        const n_cxx_base_entry *base    = &bases[i];
        const n_cxx_type       *base_ti = n_cxx_base_type(base);
        if (!base_ti || base_ti->kind != N_CXX_TYPE_RECORD)
            continue;

        const auto *base_rec =
            reinterpret_cast<const n_cxx_record_type *>(base_ti);
        const bool next_public =
            path_public && ((base->flags & N_CXX_BASE_PUBLIC) != 0);

        if (st.have_object) {
            const void *base_ptr = compute_base_ptr(obj_ptr, base);
            if (!base_ptr)
                continue;
            find_public_base_dfs(base_rec, base_ptr, nullptr, 0, next_public, st);
        } else if ((base->flags & N_CXX_BASE_VIRTUAL) != 0) {
            find_public_base_dfs(base_rec, nullptr, base_ti, 0, next_public, st);
        } else {
            find_public_base_dfs(base_rec, nullptr, vbase_root,
                                 static_off + base->location, next_public, st);
        }

        if (st.ambiguous)
            return;
        if (!st.is_diamond && st.found)
            return;
    }
}

bool find_public_base(const n_cxx_record_type *derived_rec,
                      const void *derived_ptr,
                      const n_cxx_type *target_ti,
                      bool have_object,
                      void *&out_ptr) noexcept {
    public_base_search st{};
    st.target_ti   = target_ti;
    st.have_object = have_object;
    st.is_diamond  = (derived_rec->head.flags & N_CXX_TYPE_DIAMOND) != 0;

    find_public_base_dfs(derived_rec, derived_ptr, nullptr, 0, true, st);

    if (st.found && st.found_public && !st.ambiguous) {
        out_ptr = have_object ? const_cast<void *>(st.found_ptr) : nullptr;
        return true;
    }
    return false;
}

// Check whether exact subobject (target_ti, target_ptr) exists inside (rec, obj_ptr),
// tracking both existence (found_any) and public accessibility (found_public).
void has_subobject_dfs(const n_cxx_record_type *rec,
                       const void *obj_ptr,
                       const n_cxx_type *target_ti,
                       const void *target_ptr,
                       bool path_public,
                       bool &found_any,
                       bool &found_public) noexcept {
    if (found_public)
        return;

    if (obj_ptr == target_ptr && n_cxx_type_equal(&rec->head, target_ti)) {
        found_any = true;
        if (path_public)
            found_public = true;
        return;
    }

    const n_cxx_base_entry *bases = n_cxx_record_bases(rec);
    if (!bases)
        return;

    for (uint64_t i = 0; i < rec->base_count; ++i) {
        const n_cxx_base_entry *base    = &bases[i];
        const n_cxx_type       *base_ti = n_cxx_base_type(base);
        if (!base_ti || base_ti->kind != N_CXX_TYPE_RECORD)
            continue;

        const auto *base_rec =
            reinterpret_cast<const n_cxx_record_type *>(base_ti);
        const void *base_ptr = compute_base_ptr(obj_ptr, base);
        if (!base_ptr)
            continue;
        const bool next_public =
            path_public && ((base->flags & N_CXX_BASE_PUBLIC) != 0);

        has_subobject_dfs(base_rec, base_ptr, target_ti, target_ptr,
                          next_public, found_any, found_public);
        if (found_public)
            return;
    }
}

struct dynamic_cast_walk {
    const void       *sub;
    const n_cxx_type *src;
    const n_cxx_type *dst;
    int64_t           known_offset;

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

void dynamic_cast_dfs(const n_cxx_record_type *rec,
                      const void *obj_ptr,
                      bool path_public_from_m,
                      dynamic_cast_walk &w) noexcept {
    if (obj_ptr == w.sub && n_cxx_type_equal(&rec->head, w.src)) {
        if (path_public_from_m)
            w.src_public_in_m = true;
    }

    if (n_cxx_type_equal(&rec->head, w.dst)) {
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
        if (w.known_offset != N_CXX_CAST_NOT_PUBLIC_BASE &&
            !w.downcast_ambiguous && w.downcast_dst != obj_ptr) {
            bool found_any    = false;
            bool found_public = false;
            if (w.known_offset >= 0 &&
                reinterpret_cast<uintptr_t>(obj_ptr) +
                        static_cast<uintptr_t>(w.known_offset) ==
                    reinterpret_cast<uintptr_t>(w.sub)) {
                found_any    = true;
                found_public = true;
            } else {
                has_subobject_dfs(rec, obj_ptr, w.src, w.sub, true,
                                  found_any, found_public);
            }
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

    const n_cxx_base_entry *bases = n_cxx_record_bases(rec);
    if (!bases)
        return;

    for (uint64_t i = 0; i < rec->base_count; ++i) {
        const n_cxx_base_entry *base    = &bases[i];
        const n_cxx_type       *base_ti = n_cxx_base_type(base);
        if (!base_ti || base_ti->kind != N_CXX_TYPE_RECORD)
            continue;

        const auto *base_rec =
            reinterpret_cast<const n_cxx_record_type *>(base_ti);
        const void *base_ptr = compute_base_ptr(obj_ptr, base);
        if (!base_ptr)
            continue;
        const bool next_public =
            path_public_from_m && ((base->flags & N_CXX_BASE_PUBLIC) != 0);

        dynamic_cast_dfs(base_rec, base_ptr, next_public, w);
    }
}

// =========================================================================
// §7 Exception Type Matching ([except.handle] & [conv.qual])
// =========================================================================

constexpr uint64_t kQualNoRemoveMask =
    N_CXX_TYPE_CONST | N_CXX_TYPE_VOLATILE | N_CXX_TYPE_RESTRICT;
constexpr uint64_t kQualNoAddMask = N_CXX_TYPE_NOEXCEPT;

inline const n_cxx_type *void_type_info() noexcept {
    return reinterpret_cast<const n_cxx_type *>(&typeid(void));
}

inline const n_cxx_type *nullptr_type_info() noexcept {
    return reinterpret_cast<const n_cxx_type *>(&typeid(std::nullptr_t));
}

bool can_catch_nested(const n_cxx_type *catch_ti,
                      const n_cxx_type *thrown_ti) noexcept {
    if (!catch_ti || !thrown_ti)
        return false;

    if (catch_ti->kind == N_CXX_TYPE_POINTER) {
        if (thrown_ti->kind != N_CXX_TYPE_POINTER)
            return false;
        const auto *cp = reinterpret_cast<const n_cxx_pointer_type *>(catch_ti);
        const auto *tp = reinterpret_cast<const n_cxx_pointer_type *>(thrown_ti);

        if ((tp->head.flags & ~cp->head.flags & kQualNoRemoveMask) != 0)
            return false;
        if ((cp->head.flags & ~tp->head.flags & kQualNoAddMask) != 0)
            return false;

        const n_cxx_type *c_pointee = n_cxx_pointer_pointee(cp);
        const n_cxx_type *t_pointee = n_cxx_pointer_pointee(tp);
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
        const auto *cm = reinterpret_cast<const n_cxx_member_ptr_type *>(catch_ti);
        const auto *tm = reinterpret_cast<const n_cxx_member_ptr_type *>(thrown_ti);

        if ((tm->head.flags & ~cm->head.flags & kQualNoRemoveMask) != 0)
            return false;
        if ((cm->head.flags & ~tm->head.flags & kQualNoAddMask) != 0)
            return false;
        if (!n_cxx_type_equal(n_cxx_member_ptr_record(cm),
                              n_cxx_member_ptr_record(tm)))
            return false;

        const n_cxx_type *c_pointee = n_cxx_member_ptr_pointee(cm);
        const n_cxx_type *t_pointee = n_cxx_member_ptr_pointee(tm);
        if (n_cxx_type_equal(c_pointee, t_pointee))
            return true;

        if ((cm->head.flags & N_CXX_TYPE_CONST) == 0)
            return false;
        return can_catch_nested(c_pointee, t_pointee);
    }

    return false;
}

bool can_catch(const n_cxx_type *catch_ti,
               const n_cxx_type *thrown_ti,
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

        const auto *cp = reinterpret_cast<const n_cxx_pointer_type *>(catch_ti);
        const auto *tp = reinterpret_cast<const n_cxx_pointer_type *>(thrown_ti);

        // Qualification conversion checks.
        if ((tp->head.flags & ~cp->head.flags & kQualNoRemoveMask) != 0)
            return false;
        if ((cp->head.flags & ~tp->head.flags & kQualNoAddMask) != 0)
            return false;

        void *ptr_val = adjusted_ptr ? *static_cast<void **>(adjusted_ptr) : nullptr;

        const n_cxx_type *c_pointee = n_cxx_pointer_pointee(cp);
        const n_cxx_type *t_pointee = n_cxx_pointer_pointee(tp);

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
            c_pointee->kind == N_CXX_TYPE_RECORD &&
            t_pointee->kind == N_CXX_TYPE_RECORD) {
            const auto *t_rec =
                reinterpret_cast<const n_cxx_record_type *>(t_pointee);
            void *base_ptr = nullptr;
            if (find_public_base(t_rec, ptr_val, c_pointee,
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
            reinterpret_cast<const n_cxx_member_ptr_type *>(catch_ti);

        // [except.handle] bullet 4: std::nullptr_t converts to any member pointer.
        if (n_cxx_type_equal(thrown_ti, nullptr_type_info())) {
            const n_cxx_type *c_pointee = n_cxx_member_ptr_pointee(cm);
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
            reinterpret_cast<const n_cxx_member_ptr_type *>(thrown_ti);

        if ((tm->head.flags & ~cm->head.flags & kQualNoRemoveMask) != 0)
            return false;
        if ((cm->head.flags & ~tm->head.flags & kQualNoAddMask) != 0)
            return false;
        if (!n_cxx_type_equal(n_cxx_member_ptr_record(cm),
                              n_cxx_member_ptr_record(tm)))
            return false;

        const n_cxx_type *c_pointee = n_cxx_member_ptr_pointee(cm);
        const n_cxx_type *t_pointee = n_cxx_member_ptr_pointee(tm);
        if (n_cxx_type_equal(c_pointee, t_pointee))
            return true;

        if ((cm->head.flags & N_CXX_TYPE_CONST) != 0)
            return can_catch_nested(c_pointee, t_pointee);

        return false;
    }

    // 3. Exact match for non-pointer types (scalar, enum, record, array, function)
    if (n_cxx_type_equal(catch_ti, thrown_ti))
        return true;

    // 4. Record object/reference catch: unambiguous public base upcast
    if (catch_ti->kind == N_CXX_TYPE_RECORD &&
        thrown_ti->kind == N_CXX_TYPE_RECORD) {
        const auto *thrown_rec =
            reinterpret_cast<const n_cxx_record_type *>(thrown_ti);
        void *base_ptr = nullptr;
        if (find_public_base(thrown_rec, adjusted_ptr, catch_ti,
                             /*have_object=*/true, base_ptr)) {
            adjusted_ptr = base_ptr;
            return true;
        }
    }

    return false;
}

// =========================================================================
// §6.1 64-bit Atomic Static Local Initialization Gate States
// =========================================================================

constexpr uint64_t kOnceUninit     = 0;
constexpr uint64_t kOnceInit       = 1;
constexpr uint64_t kOnceInProgress = 2;
constexpr uint64_t kOnceWaiting    = 3;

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
    n_exc_dec_ref(obj_from_hdr(hdr));
}

void dependent_exception_discard(n_unwind_exception *ex) noexcept {
    n_cxx_exception_header *dep = hdr_from_unwind(ex);
    void *primary = dep->primary_object;
    free_raw_exception(dep);
    n_exc_dec_ref(primary);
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
        const int   tlen  = hdr->type ? static_cast<int>(hdr->type->name_bytes) : 9;
        void *obj = thrown_object_of(hdr);
        if (hdr->type && obj) {
            const auto *std_ex_ti =
                reinterpret_cast<const n_cxx_type *>(&typeid(std::exception));
            void *adj = obj;
            if (can_catch(std_ex_ti, hdr->type, adj) && adj != nullptr) {
                const auto *e = static_cast<const std::exception *>(adj);
                std::fprintf(stderr,
                             "nocturne c++: terminating due to uncaught exception of type %.*s: %s\n",
                             tlen, tname, e->what());
                std::abort();
            }
        }
        std::fprintf(stderr,
                     "nocturne c++: terminating due to uncaught exception of type %.*s\n",
                     tlen, tname);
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

N_CXX_ABI_VIS void *n_exc_prepare(uint64_t payload_bytes,
                                  const n_cxx_type *type,
                                  void (*dtor)(void *)) {
    if (payload_bytes > UINT64_MAX - sizeof(n_cxx_exception_header) - 16ULL)
        n_cxx_panic(N_CXX_PANIC_TERMINATE);
    const uint64_t total = sizeof(n_cxx_exception_header) + payload_bytes;
    void *raw = alloc_raw_exception(total);
    if (!raw)
        n_cxx_panic(N_CXX_PANIC_TERMINATE);

    auto *hdr = static_cast<n_cxx_exception_header *>(raw);
    void *payload = obj_from_hdr(hdr);
    hdr->ref_count          = 0;
    hdr->handler_count      = 0;
    hdr->type               = type;
    hdr->dtor               = dtor;
    hdr->adjusted_ptr       = payload;
    hdr->next_caught        = nullptr;
    hdr->terminate_handler  = std::get_terminate();
    hdr->unexpected_handler = std::get_unexpected();
    hdr->kind               = N_CXX_EXCEPTION_PRIMARY;
    hdr->primary_object     = payload;
    hdr->unwind.language    = N_CXX_EXCEPTION_LANGUAGE;
    hdr->unwind.discard     = primary_exception_discard;
    hdr->unwind.target      = 0;
    hdr->unwind.reserved    = 0;
    return payload;
}

N_CXX_ABI_VIS void n_exc_discard(void *payload) {
    if (!payload)
        return;
    free_raw_exception(hdr_from_obj(payload));
}

N_CXX_ABI_VIS [[noreturn]] void n_exc_raise(void *payload) {
    if (payload == nullptr) {
        // Rethrow the currently active caught exception (`throw;`).
        if (top_is_foreign()) {
            n_unwind_exception *foreign   = g_eh_globals.foreign_exception;
            g_eh_globals.foreign_rethrown = 1;

            n_unwind_raise(foreign);

            g_eh_globals.foreign_rethrown = 0;
            n_cxx_panic(N_CXX_PANIC_TERMINATE);
        }

        n_cxx_exception_header *hdr = g_eh_globals.caught_exceptions;
        if (hdr != nullptr) {
            // Flip handler_count negative to signal active rethrow to n_exc_leave.
            hdr->handler_count = -hdr->handler_count;
            hdr->adjusted_ptr  = thrown_object_of(hdr);
            g_eh_globals.uncaught_exceptions += 1;

            n_unwind_raise(&hdr->unwind);

            (void)n_exc_enter(&hdr->unwind, N_EXC_ENTER_CATCH);
            invoke_terminate_handler(hdr->terminate_handler);
        }

        // `throw;` called with no active caught exception.
        n_cxx_panic(N_CXX_PANIC_TERMINATE);
    }

    // Raise a newly prepared exception object.
    n_cxx_exception_header *hdr = hdr_from_obj(payload);
    hdr->ref_count          = 1;
    hdr->handler_count      = 0;
    hdr->adjusted_ptr       = payload;
    hdr->next_caught        = nullptr;
    hdr->terminate_handler  = std::get_terminate();
    hdr->unexpected_handler = std::get_unexpected();
    g_eh_globals.uncaught_exceptions += 1;

    n_unwind_raise(&hdr->unwind);

    // n_unwind_raise only returns when no handler matches or unwinding fails.
    (void)n_exc_enter(&hdr->unwind, N_EXC_ENTER_CATCH);
    invoke_terminate_handler(hdr->terminate_handler);
}

N_CXX_ABI_VIS void *n_exc_enter(n_unwind_exception *ex, uint64_t mode) {
    if (mode == N_EXC_ENTER_PEEK) {
        if (!is_native_exception(ex))
            return ex ? static_cast<void *>(ex + 1) : nullptr;
        return hdr_from_unwind(ex)->adjusted_ptr;
    }
    if (mode != N_EXC_ENTER_CATCH)
        n_cxx_panic(N_CXX_PANIC_TERMINATE);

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
        n_cxx_panic(N_CXX_PANIC_TERMINATE);
    g_eh_globals.foreign_exception = ex;
    g_eh_globals.foreign_depth     = g_eh_globals.native_depth;
    g_eh_globals.foreign_rethrown  = 0;
    return ex ? static_cast<void *>(ex + 1) : nullptr;
}

N_CXX_ABI_VIS void n_exc_leave(void) {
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
                    n_exc_dec_ref(primary);
                } else {
                    n_exc_dec_ref(obj_from_hdr(hdr));
                }
            }
        }
    }
}

N_CXX_ABI_VIS uint64_t n_exc_match(n_unwind_exception *ex,
                                   const void *catch_type) {
    if (!is_native_exception(ex))
        return 0;

    n_cxx_exception_header *hdr = hdr_from_unwind(ex);
    void *obj = thrown_object_of(hdr);
    if (!obj || !hdr->type)
        n_cxx_panic(N_CXX_PANIC_TERMINATE);

    const auto *catch_ti = static_cast<const n_cxx_type *>(catch_type);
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

N_CXX_ABI_VIS [[noreturn]] void n_cxx_panic(uint64_t reason) {
    switch (reason) {
    case N_CXX_PANIC_TERMINATE:
        std::terminate();
    case N_CXX_PANIC_PURE_VIRTUAL:
        nocturne_abort("pure virtual function called");
    case N_CXX_PANIC_DELETED_VIRTUAL:
        nocturne_abort("deleted virtual function called");
    case N_CXX_PANIC_BAD_CAST:
#if defined(__cpp_exceptions)
        throw std::bad_cast();
#else
        std::terminate();
#endif
    case N_CXX_PANIC_BAD_TYPEID:
#if defined(__cpp_exceptions)
        throw std::bad_typeid();
#else
        std::terminate();
#endif
    case N_CXX_PANIC_BAD_ARRAY_LEN:
#if defined(__cpp_exceptions)
        throw std::bad_array_new_length();
#else
        std::terminate();
#endif
    default:
        nocturne_abort("unknown panic reason");
    }
}

N_CXX_ABI_VIS [[noreturn]] void n_cxx_panic_terminate(void) {
    n_cxx_panic(N_CXX_PANIC_TERMINATE);
}

N_CXX_ABI_VIS [[noreturn]] void n_cxx_panic_pure_virtual(void) {
    n_cxx_panic(N_CXX_PANIC_PURE_VIRTUAL);
}

N_CXX_ABI_VIS [[noreturn]] void n_cxx_panic_deleted_virtual(void) {
    n_cxx_panic(N_CXX_PANIC_DELETED_VIRTUAL);
}

N_CXX_ABI_VIS void *n_cxx_cast(const void *obj,
                               const n_cxx_type *src,
                               const n_cxx_type *dst,
                               int64_t known_offset) {
    if (!obj || !src || !dst)
        return nullptr;
    if (src->kind != N_CXX_TYPE_RECORD || dst->kind != N_CXX_TYPE_RECORD)
        return nullptr;
    if (n_cxx_type_equal(src, dst))
        return const_cast<void *>(obj);

    // Inline 1-load vptr-centered vtable layout (§3):
    //   vptr[-2] (-16): offset_to_top
    //   vptr[-1] ( -8): type_rel (self-relative from &vptr[-1] to n_cxx_type)
    const int64_t *vptr = *reinterpret_cast<const int64_t *const *>(obj);
    if (!vptr)
        return nullptr;
    const n_cxx_type *whole_type = n_cxx_vptr_type(vptr);
    if (!whole_type || whole_type->kind != N_CXX_TYPE_RECORD)
        return nullptr;

    const int64_t offset_to_top = n_cxx_vptr_offset_to_top(vptr);
    const auto *whole_ptr =
        static_cast<const uint8_t *>(obj) + offset_to_top;
    const auto *whole_rec =
        reinterpret_cast<const n_cxx_record_type *>(whole_type);

    // O(1) fast path when casting directly to the most-derived type (§7).
    if (n_cxx_type_equal(whole_type, dst)) {
        if (known_offset == N_CXX_CAST_NOT_PUBLIC_BASE)
            return nullptr;
        if (known_offset >= 0 && offset_to_top == -known_offset)
            return const_cast<uint8_t *>(whole_ptr);

        bool found_any    = false;
        bool found_public = false;
        has_subobject_dfs(whole_rec, whole_ptr, src, obj, true,
                          found_any, found_public);
        return found_public ? const_cast<uint8_t *>(whole_ptr) : nullptr;
    }

    // General runtime check ([expr.dynamic.cast] 8.1 downcast + 8.2 crosscast).
    dynamic_cast_walk w{};
    w.sub          = obj;
    w.src          = src;
    w.dst          = dst;
    w.known_offset = known_offset;

    dynamic_cast_dfs(whole_rec, whole_ptr, true, w);

    // (8.1) Downcast: obj is a public base of a unique dst subobject derived from obj.
    if (w.downcast_dst != nullptr && !w.downcast_ambiguous && w.downcast_public)
        return const_cast<void *>(w.downcast_dst);

    // (8.2) Crosscast: obj is a public base of M, and M has an unambiguous public base dst.
    if (w.src_public_in_m && w.m_dst_ptr != nullptr &&
        w.m_dst_public && !w.m_dst_ambiguous)
        return const_cast<void *>(w.m_dst_ptr);

    // Direct upcast fallback ([expr.dynamic.cast] 5) if invoked dynamically.
    const auto *src_rec = reinterpret_cast<const n_cxx_record_type *>(src);
    void *upcast_ptr = nullptr;
    if (find_public_base(src_rec, obj, dst, /*have_object=*/true, upcast_ptr))
        return upcast_ptr;

    return nullptr;
}

N_CXX_ABI_VIS uint64_t n_once_enter(uint64_t *gate) {
    uint64_t state = __atomic_load_n(gate, __ATOMIC_ACQUIRE);
    for (;;) {
        if (state == kOnceInit)
            return 0;

        if (state == kOnceUninit) {
            uint64_t expected = kOnceUninit;
            if (__atomic_compare_exchange_n(gate, &expected, kOnceInProgress,
                                            false, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE))
                return 1;
            state = expected;
            continue;
        }

        if (state == kOnceInProgress) {
            uint64_t expected = kOnceInProgress;
            if (!__atomic_compare_exchange_n(gate, &expected, kOnceWaiting,
                                             false, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE)) {
                state = expected;
                continue;
            }
            state = kOnceWaiting;
        }

        n_wait_on_address64(reinterpret_cast<size_t>(gate),
                            kOnceWaiting,
                            N_CLOCK_NEVER);
        state = __atomic_load_n(gate, __ATOMIC_ACQUIRE);
    }
}

N_CXX_ABI_VIS void n_once_leave(uint64_t *gate, uint64_t succeeded) {
    const uint64_t next = (succeeded != 0) ? kOnceInit : kOnceUninit;
    const uint64_t prev = __atomic_exchange_n(gate, next, __ATOMIC_RELEASE);
    if (prev == kOnceWaiting)
        n_wake_address(reinterpret_cast<size_t>(gate), 0);
}

// =========================================================================
// Supporting Native Runtime Helpers (std::exception_ptr & uncaught_exceptions)
// =========================================================================

N_CXX_ABI_VIS uint64_t n_exc_uncaught_count(void) {
    return g_eh_globals.uncaught_exceptions;
}

N_CXX_ABI_VIS const n_cxx_type *n_exc_current_type(void) {
    if (top_is_foreign())
        return nullptr;
    n_cxx_exception_header *hdr = g_eh_globals.caught_exceptions;
    return hdr ? hdr->type : nullptr;
}

N_CXX_ABI_VIS void n_exc_inc_ref(void *payload) {
    if (!payload)
        return;
    n_cxx_exception_header *hdr = hdr_from_obj(payload);
    __atomic_fetch_add(&hdr->ref_count, 1ULL, __ATOMIC_ACQ_REL);
}

N_CXX_ABI_VIS void n_exc_dec_ref(void *payload) {
    if (!payload)
        return;
    n_cxx_exception_header *hdr = hdr_from_obj(payload);
    if (__atomic_sub_fetch(&hdr->ref_count, 1ULL, __ATOMIC_ACQ_REL) == 0) {
        if (hdr->dtor != nullptr)
            hdr->dtor(payload);
        n_exc_discard(payload);
    }
}

N_CXX_ABI_VIS void *n_exc_current_primary(void) {
    if (top_is_foreign())
        return nullptr;
    n_cxx_exception_header *hdr = g_eh_globals.caught_exceptions;
    if (!hdr)
        return nullptr;
    void *primary = thrown_object_of(hdr);
    n_exc_inc_ref(primary);
    return primary;
}

N_CXX_ABI_VIS void n_exc_rethrow_primary(void *payload) {
    if (!payload)
        return;

    n_cxx_exception_header *primary_hdr = hdr_from_obj(payload);
    void *raw = alloc_raw_exception(sizeof(n_cxx_exception_header));
    if (!raw)
        n_cxx_panic(N_CXX_PANIC_TERMINATE);

    auto *dep = static_cast<n_cxx_exception_header *>(raw);
    n_exc_inc_ref(payload);

    dep->ref_count          = 0;
    dep->handler_count      = 0;
    dep->type               = primary_hdr->type;
    dep->dtor               = nullptr;
    dep->adjusted_ptr       = payload;
    dep->next_caught        = nullptr;
    dep->terminate_handler  = std::get_terminate();
    dep->unexpected_handler = std::get_unexpected();
    dep->kind               = N_CXX_EXCEPTION_DEPENDENT;
    dep->primary_object     = payload;
    dep->unwind.language    = N_CXX_EXCEPTION_LANGUAGE;
    dep->unwind.discard     = dependent_exception_discard;
    dep->unwind.target      = 0;
    dep->unwind.reserved    = 0;

    g_eh_globals.uncaught_exceptions += 1;

    n_unwind_raise(&dep->unwind);

    (void)n_exc_enter(&dep->unwind, N_EXC_ENTER_CATCH);
}

} // extern "C"

#endif // defined(__nocturne__)
