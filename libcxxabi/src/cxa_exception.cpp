//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//
//  C++ の例外：中核のライブラリーの巻き戻し（n_unwind_raise、docs/nocturne-native-abi.md の §0）の上に、
//  throw、catch、rethrow、std::exception_ptr の関数を実装する。型を照らす関数 __cxx_unwind_handler もここにある。
//
//===----------------------------------------------------------------------===//

#include "cxxabi.h"

#include <exception>        // for std::terminate
#include <string.h>         // for memset
#include "cxa_exception.h"
#include "cxa_handlers.h"
#include "fallback_malloc.h"
#include "private_typeinfo.h"
#include "include/atomic_support.h" // from libc++

// +---------------------------+---------------------------+---------------+
// | __cxa_exception           | n_unwind_exception "C++"  | thrown object |
// +---------------------------+---------------------------+---------------+
//                                                         ^
//                                                         |
//   +-----------------------------------------------------+
//   |
// +---------------------------+---------------------------+
// | __cxa_dependent_exception | n_unwind_exception "C++"  |
// +---------------------------+---------------------------+

namespace __cxxabiv1 {

//  Utility routines
static
inline
__cxa_exception*
cxa_exception_from_thrown_object(void* thrown_object)
{
    return static_cast<__cxa_exception*>(thrown_object) - 1;
}

// Note:  This is never called when exception_header is masquerading as a
//        __cxa_dependent_exception.
static
inline
void*
thrown_object_from_cxa_exception(__cxa_exception* exception_header)
{
    return static_cast<void*>(exception_header + 1);
}

//  巻き戻しの頭から、例外の頭を求める。巻き戻しの頭が投げた物の直前にある並びに頼る。
static
inline
__cxa_exception*
cxa_exception_from_exception_unwind_exception(n_unwind_exception* unwind_exception)
{
    return cxa_exception_from_thrown_object(unwind_exception + 1);
}

// Round s up to next multiple of a.
static inline
size_t aligned_allocation_size(size_t s, size_t a) {
    return (s + a - 1) & ~(a - 1);
}

static inline
size_t cxa_exception_size_from_exception_thrown_size(size_t size) {
    return aligned_allocation_size(size + sizeof (__cxa_exception),
                                   alignof(__cxa_exception));
}

//  自分の例外か。別のランタイムの例外は、language の値が違い、前に __cxa_exception が無い。
bool __isOurExceptionClass(const n_unwind_exception* unwind_exception) {
    return unwind_exception->language == kOurExceptionLanguage;
}

//  自分の例外にだけ使う。
bool __isDependentException(const n_unwind_exception* unwind_exception) {
    return cxa_exception_from_exception_unwind_exception(const_cast<n_unwind_exception*>(unwind_exception))->kind ==
           kDependentException;
}

//  自分の例外の、投げた物（従属の例外では、主の例外の物）。
static void* thrown_object_of(n_unwind_exception* unwind_exception) {
    if (__isDependentException(unwind_exception))
        return reinterpret_cast<__cxa_dependent_exception*>(
                   cxa_exception_from_exception_unwind_exception(unwind_exception))->primaryException;
    return unwind_exception + 1;
}

//  アトミックでなくてよい（スレッドごとの状態）
static inline int64_t incrementHandlerCount(__cxa_exception *exception) {
    return ++exception->handlerCount;
}

//  アトミックでなくてよい（スレッドごとの状態）
static inline int64_t decrementHandlerCount(__cxa_exception *exception) {
    return --exception->handlerCount;
}

/*
    自分でないランタイムが、捕まえた自分の例外を使い終わった時に呼ぶ（§0 の discard）。
    例外を、参照の数を減らして必要なら壊す。従属の例外には使わない。
*/
static
void
exception_discard(n_unwind_exception* unwind_exception)
{
    // 従属の例外がこれを指していることがあるので、参照の数が 0 になる時だけ壊す。
    __cxa_decrement_exception_refcount(unwind_exception + 1);
}

[[noreturn]] static void failed_throw(__cxa_exception* exception_header) {
//  Section 2.5.3 says:
//      * For purposes of this ABI, several things are considered exception handlers:
//      ** A terminate() call due to a throw.
//  and
//      * Upon entry, Following initialization of the catch parameter,
//          a handler must call:
//      * void *__cxa_begin_catch(void *exceptionObject );
    (void) __cxa_begin_catch(&exception_header->unwindHeader);
    std::__terminate(exception_header->terminateHandler);
}

extern "C" {

/*
    型を照らす関数（言語の表の handler。§0）。型を持つ捕捉の項（catch (T)）ごとに、巻き戻しの探す段と片付ける段が
    呼ぶ。catch (...) は types の項が 0 なので呼ばれない。type は、捕捉する型の std::type_info。
    当てはまれば、捕まえる側に渡す物の番地を adjustedPtr に覚えて 1 を返す（当てはまらない時は何も書かない）。
    自分の例外でなければ 0 を返す。
*/
_LIBCXXABI_FUNC_VIS uint64_t __cxx_unwind_handler(n_unwind_exception* unwind_exception, const void* type) {
    if (!__isOurExceptionClass(unwind_exception))
        return 0;
    __cxa_exception* exception_header = cxa_exception_from_exception_unwind_exception(unwind_exception);
    void* adjustedPtr = thrown_object_of(unwind_exception);
    const __shim_type_info* excpType = static_cast<const __shim_type_info*>(exception_header->exceptionType);
    const __shim_type_info* catchType = static_cast<const __shim_type_info*>(type);
    if (adjustedPtr == 0 || excpType == 0)
    {
        // 例外の頭が壊れている
        std::terminate();
    }
    if (catchType == 0)
        return 1;
    if (!catchType->can_catch(excpType, adjustedPtr))
        return 0;
    exception_header->adjustedPtr = adjustedPtr;
    return 1;
}

//  __cxa_exception を確保して 0 で埋める。後ろに、投げた物の thrown_size byte を置く。確保できなければ
//  std::terminate を呼ぶ。投げた物の番地を返す。
void *__cxa_allocate_exception(size_t thrown_size) throw() {
    size_t actual_size = cxa_exception_size_from_exception_thrown_size(thrown_size);

    char *raw_buffer = (char *)__aligned_malloc_with_fallback(actual_size);
    if (NULL == raw_buffer)
        std::terminate();
    __cxa_exception *exception_header = static_cast<__cxa_exception *>((void *)raw_buffer);
    ::memset(static_cast<void*>(exception_header), 0, actual_size);
    return thrown_object_from_cxa_exception(exception_header);
}


//  __cxa_allocate_exception で確保した __cxa_exception を放す。
void __cxa_free_exception(void *thrown_object) throw() {
    __aligned_free_with_fallback((void *)cxa_exception_from_thrown_object(thrown_object));
}

__cxa_exception* __cxa_init_primary_exception(void* object, std::type_info* tinfo,
                                              void(_LIBCXXABI_DTOR_FUNC* dest)(void*)) throw() {
  __cxa_exception* exception_header = cxa_exception_from_thrown_object(object);
  exception_header->referenceCount = 0;
  exception_header->unexpectedHandler = std::get_unexpected();
  exception_header->terminateHandler = std::get_terminate();
  exception_header->exceptionType = tinfo;
  exception_header->exceptionDestructor = dest;
  exception_header->adjustedPtr = object;
  exception_header->kind = kPrimaryException;
  exception_header->unwindHeader.language = kOurExceptionLanguage;
  exception_header->unwindHeader.discard = exception_discard;

  return exception_header;
}

//  __cxa_dependent_exception を確保して 0 で埋め、その番地を返す。
void * __cxa_allocate_dependent_exception () {
    size_t actual_size = sizeof(__cxa_dependent_exception);
    void *ptr = __aligned_malloc_with_fallback(actual_size);
    if (NULL == ptr)
        std::terminate();
    ::memset(ptr, 0, actual_size);
    return ptr;
}


//  __cxa_dependent_exception を放す。主の例外の参照の数は変えない。
void __cxa_free_dependent_exception (void * dependent_exception) {
    __aligned_free_with_fallback(dependent_exception);
}


// 例外を投げる
/*
生成されたコードは、throw の値で投げる物を作った後に __cxa_throw を呼ぶ。__cxa_throw は戻らない。
- 投げた物の番地から __cxa_exception を求める。
- 今の unexpected_handler と terminate_handler、引数の tinfo と dest を __cxa_exception に覚える。
- 巻き戻しの頭の language を設定し、捕まえていない例外の数を増やす。
- n_unwind_raise を呼ぶ。捕まえるフレームが無ければ n_unwind_raise は戻るので、terminate を呼ぶ。
*/
void
__cxa_throw(void *thrown_object, std::type_info *tinfo, void (_LIBCXXABI_DTOR_FUNC *dest)(void *)) {
  __cxa_eh_globals* globals = __cxa_get_globals();
  globals->uncaughtExceptions += 1; // Not atomically, since globals are thread-local

  __cxa_exception* exception_header = __cxa_init_primary_exception(thrown_object, tinfo, dest);
  exception_header->referenceCount = 1; // This is a newly allocated exception, no need for thread safety.

  n_unwind_raise(&exception_header->unwindHeader);
  //  捕まえるフレームが無い時と、巻き戻しの表が壊れている時だけ、ここへ来る。
  failed_throw(exception_header);
}


/*
捕まえる側に渡す物の番地は __cxx_unwind_handler が求め、例外の頭（__cxa_exception か
__cxa_dependent_exception）に覚えてある。自分の例外にだけ使う。
*/
void *__cxa_get_exception_ptr(void *unwind_exception) throw() {
    return cxa_exception_from_exception_unwind_exception(
        static_cast<n_unwind_exception*>(unwind_exception))->adjustedPtr;
}

/*
This routine can catch foreign or native exceptions.  If native, the exception
can be a primary or dependent variety.  This routine may remain blissfully
ignorant of whether the native exception is primary or dependent.

If the exception is native:
* Increment's the exception's handler count.
* Push the exception on the stack of currently-caught exceptions if it is not
  already there (from a rethrow).
* Decrements the uncaught_exception count.
* Returns the adjusted pointer to the exception object, which is stored in
  the __cxa_exception by __cxx_unwind_handler.

If the exception is foreign, this means it did not originate from one of throw
routines.  The foreign exception does not necessarily have a __cxa_exception
header.  However we can catch it here with a catch (...), or with a call
to terminate during unwinding.
* Do not try to increment the exception's handler count, we don't know where
  it is.
* Push the exception on the stack of currently-caught exceptions only if the
  stack is empty.  The foreign exception has no way to link to the current
  top of stack.  If the stack is not empty, call terminate.  Even with an
  empty stack, this is hacked in by pushing a pointer to an imaginary
  __cxa_exception block in front of the foreign exception.  It would be better
  if the __cxa_eh_globals structure had a stack of n_unwind_exception, but it
  doesn't.  It has a stack of __cxa_exception (which has a next* in it).
* Do not decrement the uncaught_exception count because we didn't increment it
  in __cxa_throw (or one of our rethrow functions).
* If we haven't terminated, assume the exception object is just past the
  n_unwind_exception and return a pointer to that.
*/
void*
__cxa_begin_catch(void* unwind_arg) throw()
{
    n_unwind_exception* unwind_exception = static_cast<n_unwind_exception*>(unwind_arg);
    bool native_exception = __isOurExceptionClass(unwind_exception);
    __cxa_eh_globals* globals = __cxa_get_globals();
    // exception_header is a hackish offset from a foreign exception, but it
    //   works as long as we're careful not to try to access any __cxa_exception
    //   parts.
    __cxa_exception* exception_header = cxa_exception_from_exception_unwind_exception(unwind_exception);

    if (native_exception)
    {
        // Increment the handler count, removing the flag about being rethrown
        exception_header->handlerCount = exception_header->handlerCount < 0 ?
            -exception_header->handlerCount + 1 : exception_header->handlerCount + 1;
        //  place the exception on the top of the stack if it's not already
        //    there by a previous rethrow
        if (exception_header != globals->caughtExceptions)
        {
            exception_header->nextException = globals->caughtExceptions;
            globals->caughtExceptions = exception_header;
        }
        globals->uncaughtExceptions -= 1;   // Not atomically, since globals are thread-local
        return exception_header->adjustedPtr;
    }
    // Else this is a foreign exception
    // If the caughtExceptions stack is not empty, terminate
    if (globals->caughtExceptions != 0)
        std::terminate();
    // Push the foreign exception on to the stack
    globals->caughtExceptions = exception_header;
    return unwind_exception + 1;
}


/*
Upon exit for any reason, a handler must call:
    void __cxa_end_catch ();

This routine can be called for either a native or foreign exception.
For a native exception:
* Locates the most recently caught exception and decrements its handler count.
* Removes the exception from the caught exception stack, if the handler count goes to zero.
* If the handler count goes down to zero, and the exception was not re-thrown
  by throw, it locates the primary exception (which may be the same as the one
  it's handling) and decrements its reference count. If that reference count
  goes to zero, the function destroys the exception. In any case, if the current
  exception is a dependent exception, it destroys that.

For a foreign exception:
* If it has been rethrown, there is nothing to do.
* Otherwise delete the exception (its discard) and pop the catch stack to empty.
*/
void __cxa_end_catch() {
    __cxa_eh_globals* globals = __cxa_get_globals_fast(); // __cxa_get_globals called in __cxa_begin_catch
    __cxa_exception* exception_header = globals->caughtExceptions;
    // If we've rethrown a foreign exception, then globals->caughtExceptions
    //    will have been made an empty stack by __cxa_rethrow() and there is
    //    nothing more to be done.  Do nothing!
    if (NULL != exception_header)
    {
        bool native_exception = __isOurExceptionClass(&exception_header->unwindHeader);
        if (native_exception)
        {
            // This is a native exception
            if (exception_header->handlerCount < 0)
            {
                //  The exception has been rethrown by __cxa_rethrow, so don't delete it
                if (0 == incrementHandlerCount(exception_header))
                {
                    //  Remove from the chain of uncaught exceptions
                    globals->caughtExceptions = exception_header->nextException;
                    // but don't destroy
                }
                // Keep handlerCount negative in case there are nested catch's
                //   that need to be told that this exception is rethrown.  Don't
                //   erase this rethrow flag until the exception is recaught.
            }
            else
            {
                // The native exception has not been rethrown
                if (0 == decrementHandlerCount(exception_header))
                {
                    //  Remove from the chain of uncaught exceptions
                    globals->caughtExceptions = exception_header->nextException;
                    // Destroy this exception, being careful to distinguish
                    //    between dependent and primary exceptions
                    if (__isDependentException(&exception_header->unwindHeader))
                    {
                        // Reset exception_header to primaryException and deallocate the dependent exception
                        __cxa_dependent_exception* dep_exception_header =
                            reinterpret_cast<__cxa_dependent_exception*>(exception_header);
                        exception_header =
                            cxa_exception_from_thrown_object(dep_exception_header->primaryException);
                        __cxa_free_dependent_exception(dep_exception_header);
                    }
                    // Destroy the primary exception only if its referenceCount goes to 0
                    //    (this decrement must be atomic)
                    __cxa_decrement_exception_refcount(thrown_object_from_cxa_exception(exception_header));
                }
            }
        }
        else
        {
            // The foreign exception has not been rethrown.  Pop the stack
            //    and delete it.  If there are nested catch's and they try
            //    to touch a foreign exception in any way, that is undefined
            //     behavior.  They likely can't since the only way to catch
            //     a foreign exception is with catch (...)!
            n_unwind_exception* foreign = &globals->caughtExceptions->unwindHeader;
            globals->caughtExceptions = 0;
            foreign->discard(foreign);
        }
    }
}

void __cxa_call_terminate(void* unwind_arg) throw() {
  __cxa_begin_catch(unwind_arg);
  std::terminate();
}

// Note:  exception_header may be masquerading as a __cxa_dependent_exception
//        and that's ok.  exceptionType is there too.
//        However watch out for foreign exceptions.  Return null for them.
std::type_info *__cxa_current_exception_type() {
//  get the current exception
    __cxa_eh_globals *globals = __cxa_get_globals_fast();
    if (NULL == globals)
        return NULL;     //  If there have never been any exceptions, there are none now.
    __cxa_exception *exception_header = globals->caughtExceptions;
    if (NULL == exception_header)
        return NULL;        //  No current exception
    if (!__isOurExceptionClass(&exception_header->unwindHeader))
        return NULL;
    return exception_header->exceptionType;
}

// Rethrowing Exceptions
/*  This routine can rethrow native or foreign exceptions.
If the exception is native:
* marks the exception object on top of the caughtExceptions stack
  (in an implementation-defined way) as being rethrown.
* If the caughtExceptions stack is empty, it calls terminate()
  (see [C++FDIS] [except.throw], 15.1.8).
* It then calls n_unwind_raise which should not return
   (terminate if it does).
  Note:  exception_header may be masquerading as a __cxa_dependent_exception
         and that's ok.
*/
void __cxa_rethrow() {
    __cxa_eh_globals* globals = __cxa_get_globals();
    __cxa_exception* exception_header = globals->caughtExceptions;
    if (NULL == exception_header)
        std::terminate();      // throw; called outside of a exception handler
    bool native_exception = __isOurExceptionClass(&exception_header->unwindHeader);
    if (native_exception)
    {
        //  Mark the exception as being rethrown (reverse the effects of __cxa_begin_catch)
        exception_header->handlerCount = -exception_header->handlerCount;
        globals->uncaughtExceptions += 1;
        //  __cxa_end_catch will remove this exception from the caughtExceptions stack if necessary
    }
    else  // this is a foreign exception
    {
        // The only way to communicate to __cxa_end_catch that we've rethrown
        //   a foreign exception, so don't delete us, is to pop the stack here
        //   which must be empty afterwards.  Then __cxa_end_catch will do
        //   nothing
        globals->caughtExceptions = 0;
    }
    n_unwind_raise(&exception_header->unwindHeader);

    //  If we get here, some kind of unwinding error has occurred.
    __cxa_begin_catch(&exception_header->unwindHeader);
    if (native_exception)
        std::__terminate(exception_header->terminateHandler);
    // Foreign exception: can't get exception_header->terminateHandler
    std::terminate();
}

/*
    If thrown_object is not null, atomically increment the referenceCount field
    of the __cxa_exception header associated with the thrown object referred to
    by thrown_object.

    Requires:  If thrown_object is not NULL, it is a native exception.
*/
void
__cxa_increment_exception_refcount(void *thrown_object) throw() {
    if (thrown_object != NULL )
    {
        __cxa_exception* exception_header = cxa_exception_from_thrown_object(thrown_object);
        std::__libcpp_atomic_add(&exception_header->referenceCount, size_t(1));
    }
}

/*
    If thrown_object is not null, atomically decrement the referenceCount field
    of the __cxa_exception header associated with the thrown object referred to
    by thrown_object.  If the referenceCount drops to zero, destroy and
    deallocate the exception.

    Requires:  If thrown_object is not NULL, it is a native exception.
*/
_LIBCXXABI_NO_CFI
void __cxa_decrement_exception_refcount(void *thrown_object) throw() {
    if (thrown_object != NULL )
    {
        __cxa_exception* exception_header = cxa_exception_from_thrown_object(thrown_object);
        if (std::__libcpp_atomic_add(&exception_header->referenceCount, size_t(-1)) == 0)
        {
            if (NULL != exception_header->exceptionDestructor)
                exception_header->exceptionDestructor(thrown_object);
            __cxa_free_exception(thrown_object);
        }
    }
}

/*
    Returns a pointer to the thrown object (if any) at the top of the
    caughtExceptions stack.  Atomically increment the exception's referenceCount.
    If there is no such thrown object or if the thrown object is foreign,
    returns null.

    We can use __cxa_get_globals_fast here to get the globals because if there have
    been no exceptions thrown, ever, on this thread, we can return NULL without
    the need to allocate the exception-handling globals.
*/
void *__cxa_current_primary_exception() throw() {
//  get the current exception
    __cxa_eh_globals* globals = __cxa_get_globals_fast();
    if (NULL == globals)
        return NULL;        //  If there are no globals, there is no exception
    __cxa_exception* exception_header = globals->caughtExceptions;
    if (NULL == exception_header)
        return NULL;        //  No current exception
    if (!__isOurExceptionClass(&exception_header->unwindHeader))
        return NULL;        // Can't capture a foreign exception (no way to refcount it)
    if (__isDependentException(&exception_header->unwindHeader)) {
        __cxa_dependent_exception* dep_exception_header =
            reinterpret_cast<__cxa_dependent_exception*>(exception_header);
        exception_header = cxa_exception_from_thrown_object(dep_exception_header->primaryException);
    }
    void* thrown_object = thrown_object_from_cxa_exception(exception_header);
    __cxa_increment_exception_refcount(thrown_object);
    return thrown_object;
}

/*
    Called by a runtime that is not ours when it has caught a dependent exception
    and is done with it: the referenceCount stored in the primary exception is
    decremented, destroying the primary if necessary.  Finally the dependent
    exception is destroyed.
*/
static
void
dependent_exception_discard(n_unwind_exception* unwind_exception)
{
    __cxa_dependent_exception* dep_exception_header =
                      reinterpret_cast<__cxa_dependent_exception*>(unwind_exception + 1) - 1;
    __cxa_decrement_exception_refcount(dep_exception_header->primaryException);
    __cxa_free_dependent_exception(dep_exception_header);
}

/*
    If thrown_object is not null, allocate, initialize and throw a dependent
    exception.
*/
void
__cxa_rethrow_primary_exception(void* thrown_object)
{
    if ( thrown_object != NULL )
    {
        // thrown_object guaranteed to be native because
        //   __cxa_current_primary_exception returns NULL for foreign exceptions
        __cxa_exception* exception_header = cxa_exception_from_thrown_object(thrown_object);
        __cxa_dependent_exception* dep_exception_header =
            static_cast<__cxa_dependent_exception*>(__cxa_allocate_dependent_exception());
        dep_exception_header->primaryException = thrown_object;
        __cxa_increment_exception_refcount(thrown_object);
        dep_exception_header->exceptionType = exception_header->exceptionType;
        dep_exception_header->unexpectedHandler = std::get_unexpected();
        dep_exception_header->terminateHandler = std::get_terminate();
        dep_exception_header->adjustedPtr = thrown_object;
        dep_exception_header->kind = kDependentException;
        dep_exception_header->unwindHeader.language = kOurExceptionLanguage;
        dep_exception_header->unwindHeader.discard = dependent_exception_discard;
        __cxa_get_globals()->uncaughtExceptions += 1;
        n_unwind_raise(&dep_exception_header->unwindHeader);
        // Some sort of unwinding error.  Note that terminate is a handler.
        __cxa_begin_catch(&dep_exception_header->unwindHeader);
    }
    // If we return client will call terminate()
}

bool
__cxa_uncaught_exception() throw() { return __cxa_uncaught_exceptions() != 0; }

uint64_t
__cxa_uncaught_exceptions() throw()
{
    // This does not report foreign exceptions in flight
    __cxa_eh_globals* globals = __cxa_get_globals_fast();
    if (globals == 0)
        return 0;
    return globals->uncaughtExceptions;
}

} // extern "C"

}  // abi
