// RUN: not %tsuki_cc1 -ftsuki-abi-compat=banana %s -fsyntax-only 2>&1 | FileCheck --check-prefix=INVALID %s
// RUN: not %tsuki_cc1 -ftsuki-abi-compat=2.9 %s -fsyntax-only 2>&1 | FileCheck --check-prefix=INVALID %s
// RUN: not %tsuki_cc1 -ftsuki-abi-compat=42 %s -fsyntax-only 2>&1 | FileCheck --check-prefix=INVALID %s
// RUN: not %tsuki_cc1 -ftsuki-abi-compat=3.10 %s -fsyntax-only 2>&1 | FileCheck --check-prefix=INVALID %s
// RUN: not %tsuki_cc1 -ftsuki-abi-compat=4.1 %s -fsyntax-only 2>&1 | FileCheck --check-prefix=INVALID %s
// RUN: not %tsuki_cc1 -ftsuki-abi-compat=04 %s -fsyntax-only 2>&1 | FileCheck --check-prefix=INVALID %s
// RUN: not %tsuki_cc1 -ftsuki-abi-compat=4. %s -fsyntax-only 2>&1 | FileCheck --check-prefix=INVALID %s
// RUN: not %tsuki_cc1 -ftsuki-abi-compat=4.00 %s -fsyntax-only 2>&1 | FileCheck --check-prefix=INVALID %s
// INVALID: error: invalid value '{{.*}}' in '-ftsuki-abi-compat={{.*}}'
//
// RUN: %tsuki_cc1 -ftsuki-abi-compat=3.0 %s -fsyntax-only
// RUN: %tsuki_cc1 -ftsuki-abi-compat=3.9 %s -fsyntax-only
// RUN: %tsuki_cc1 -ftsuki-abi-compat=4 %s -fsyntax-only
// RUN: %tsuki_cc1 -ftsuki-abi-compat=4.0 %s -fsyntax-only
// RUN: %tsuki_cc1 -ftsuki-abi-compat=latest %s -fsyntax-only
