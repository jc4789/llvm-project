//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include <__config>
#include <__verbose_abort>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

#if defined(__nocturne__)
#  include <nocturne/core/alloc.h>
#  include <nocturne/core/process.h>
#endif

#ifdef __BIONIC__
#  include <syslog.h>
extern "C" void android_set_abort_message(const char* msg);
#endif   // __BIONIC__

#if defined(__APPLE__) && __has_include(<CrashReporterClient.h>)
#  include <CrashReporterClient.h>
#endif

_LIBCPP_BEGIN_NAMESPACE_STD
_LIBCPP_BEGIN_EXPLICIT_ABI_ANNOTATIONS

#if defined(__nocturne__)
void __libcpp_verbose_abort(char const* format, ...) noexcept {
  // Nocturne には stderr が無いため、core.NLIB の n_log へ書き出してから終了する。
  char stack_buf[1024];
  va_list args;
  va_start(args, format);
  va_list measure;
  va_copy(measure, args);
  int needed = std::vsnprintf(stack_buf, sizeof(stack_buf), format, args);
  va_end(args);

  if (needed > 0) {
    size_t len = static_cast<size_t>(needed);
    if (len < sizeof(stack_buf)) {
      n_log(n_text{reinterpret_cast<const uint8_t*>(stack_buf), len});
    } else {
      void* heap = nullptr;
      if (n_alloc(len + 1, 0, &heap) >= 0 && heap != nullptr) {
        char* out = static_cast<char*>(heap);
        std::vsnprintf(out, len + 1, format, measure);
        n_log(n_text{reinterpret_cast<const uint8_t*>(out), len});
        n_free(heap);
      } else {
        n_log(n_text{reinterpret_cast<const uint8_t*>(stack_buf), sizeof(stack_buf) - 1});
      }
    }
  }
  va_end(measure);

  std::abort();
}
#else
[[gnu::weak]] void __libcpp_verbose_abort(char const* format, ...) noexcept {
  // Write message to stderr. We do this before formatting into a
  // buffer so that we still get some information out if that fails.
  {
    va_list list;
    va_start(list, format);
    std::vfprintf(stderr, format, list);
    va_end(list);
  }

  // Format the arguments into an allocated buffer for CrashReport & friends.
  // We leak the buffer on purpose, since we're about to abort() anyway.
  char* buffer;
  (void)buffer;
  va_list list;
  va_start(list, format);

#if defined(__APPLE__) && __has_include(<CrashReporterClient.h>)
  // Note that we should technically synchronize accesses here (by e.g. taking a lock),
  // however concretely we're only setting a pointer, so the likelihood of a race here
  // is low.
  vasprintf(&buffer, format, list);
  CRSetCrashLogMessage(buffer);
#elif defined(__BIONIC__)
  vasprintf(&buffer, format, list);

  // Show error in tombstone.
  android_set_abort_message(buffer);

  // Show error in logcat.
  openlog("libc++", 0, 0);
  syslog(LOG_CRIT, "%s", buffer);
  closelog();
#endif
  va_end(list);

  std::abort();
}
#endif

_LIBCPP_END_EXPLICIT_ABI_ANNOTATIONS
_LIBCPP_END_NAMESPACE_STD
