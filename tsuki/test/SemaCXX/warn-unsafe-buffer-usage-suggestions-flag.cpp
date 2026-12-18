// Test the -cc1 flag. There's no -fno-... option in -cc1 invocations,
// just the positive option.

// RUN: %tsuki_cc1 -std=c++20 -Wunsafe-buffer-usage -verify=OFF %s
// RUN: %tsuki_cc1 -std=c++20 -Wunsafe-buffer-usage -verify=ON %s \
// RUN:            -fsafe-buffer-usage-suggestions

// Test driver flags. Now there's both -f... and -fno-... to worry about.

// RUN: %tsuki -fsyntax-only -std=c++20 -Wunsafe-buffer-usage \
// RUN:        -Xtsuki -verify=OFF %s
// RUN: %tsuki -fsyntax-only -std=c++20 -Wunsafe-buffer-usage \
// RUN:        -fsafe-buffer-usage-suggestions \
// RUN:        -Xtsuki -verify=ON %s
// RUN: %tsuki -fsyntax-only -std=c++20 -Wunsafe-buffer-usage \
// RUN:        -fno-safe-buffer-usage-suggestions \
// RUN:        -Xtsuki -verify=OFF %s

// In case of driver flags, last flag takes precedence.

// RUN: %tsuki -fsyntax-only -std=c++20 -Wunsafe-buffer-usage \
// RUN:        -fsafe-buffer-usage-suggestions \
// RUN:        -fno-safe-buffer-usage-suggestions \
// RUN:        -Xtsuki -verify=OFF %s
// RUN: %tsuki -fsyntax-only -std=c++20 -Wunsafe-buffer-usage \
// RUN:        -fno-safe-buffer-usage-suggestions \
// RUN:        -fsafe-buffer-usage-suggestions \
// RUN:        -Xtsuki -verify=ON %s

// Passing through -Xtsuki.

// RUN: %tsuki -fsyntax-only -std=c++20 -Wunsafe-buffer-usage \
// RUN:        -Xtsuki -fsafe-buffer-usage-suggestions \
// RUN:        -Xtsuki -verify=ON %s

// -Xtsuki flags take precedence over driver flags.

// RUN: %tsuki -fsyntax-only -std=c++20 -Wunsafe-buffer-usage \
// RUN:        -Xtsuki -fsafe-buffer-usage-suggestions \
// RUN:        -fno-safe-buffer-usage-suggestions \
// RUN:        -Xtsuki -verify=ON %s
// RUN: %tsuki -fsyntax-only -std=c++20 -Wunsafe-buffer-usage \
// RUN:        -fno-safe-buffer-usage-suggestions \
// RUN:        -Xtsuki -fsafe-buffer-usage-suggestions \
// RUN:        -Xtsuki -verify=ON %s

[[tsuki::unsafe_buffer_usage]] void bar(int *);

void foo(int *x) { // \
  // ON-warning{{'x' is an unsafe pointer used for buffer access}}
  // FIXME: Better "OFF" warning?
  x[5] = 10; // \
  // ON-note    {{used in buffer access here}} \
  // OFF-warning{{unsafe buffer access}} \
  // OFF-note   {{pass -fsafe-buffer-usage-suggestions to receive code hardening suggestions}}

  x += 5;  // \
  // ON-note    {{used in pointer arithmetic here}} \
  // OFF-warning{{unsafe pointer arithmetic}} \
  // OFF-note   {{pass -fsafe-buffer-usage-suggestions to receive code hardening suggestions}}

  bar(x);  // \
  // ON-warning{{function introduces unsafe buffer manipulation}} \
  // OFF-warning{{function introduces unsafe buffer manipulation}} \
  // OFF-note   {{pass -fsafe-buffer-usage-suggestions to receive code hardening suggestions}}
}
