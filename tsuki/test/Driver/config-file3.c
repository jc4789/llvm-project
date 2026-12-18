// Needs symlinks
// UNSUPPORTED: system-windows
// REQUIRES: x86-registered-target

// RUN: rm -rf %t && mkdir %t

//--- If config file is specified by relative path (workdir/cfg-s2), it is searched for by that path.

// RUN: mkdir -p %t/workdir/subdir
// RUN: echo "@subdir/cfg-s2" > %t/workdir/cfg-1
// RUN: echo "-Wundefined-var-template" > %t/workdir/subdir/cfg-s2
//
// RUN: pushd %t
// RUN: %tsuki --config=workdir/cfg-1 -c -### %s 2>&1 | FileCheck %s -check-prefix CHECK-REL
// RUN: popd
//
// CHECK-REL: Configuration file: {{.*}}/workdir/cfg-1
// CHECK-REL: -Wundefined-var-template

//--- Config files are searched for in binary directory as well.
//
// RUN: mkdir %t/testbin
// RUN: ln -s %tsuki %t/testbin/tsuki
// RUN: echo "-Werror" > %t/testbin/aaa.cfg
// RUN: %t/testbin/tsuki --config-system-dir= --config-user-dir= --config=aaa.cfg -c -no-canonical-prefixes -### %s 2>&1 | FileCheck %s -check-prefix CHECK-BIN
//
// CHECK-BIN: Configuration file: {{.*}}/testbin/aaa.cfg
// CHECK-BIN: -Werror

//--- Invocation x86_64-unknown-linux-gnu-tsuki-g++ tries x86_64-unknown-linux-gnu-tsuki++.cfg first.
//
// RUN: mkdir %t/testdmode
// RUN: ln -s %tsuki %t/testdmode/cheribsd-riscv64-hybrid-tsuki++
// RUN: ln -s %tsuki %t/testdmode/qqq-tsuki-g++
// RUN: ln -s %tsuki %t/testdmode/x86_64-tsuki
// RUN: ln -s %tsuki %t/testdmode/i386-unknown-linux-gnu-tsuki-g++
// RUN: ln -s %tsuki %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++
// RUN: ln -s %tsuki %t/testdmode/x86_64-unknown-linux-gnu-tsuki
// RUN: touch %t/testdmode/cheribsd-riscv64-hybrid-tsuki++.cfg
// RUN: touch %t/testdmode/cheribsd-riscv64-hybrid.cfg
// RUN: touch %t/testdmode/qqq-tsuki-g++.cfg
// RUN: touch %t/testdmode/qqq.cfg
// RUN: touch %t/testdmode/x86_64-tsuki.cfg
// RUN: touch %t/testdmode/x86_64.cfg
// RUN: touch %t/testdmode/x86_64-unknown-linux-gnu-tsuki++.cfg
// RUN: touch %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++.cfg
// RUN: touch %t/testdmode/x86_64-unknown-linux-gnu-tsuki.cfg
// RUN: touch %t/testdmode/x86_64-unknown-linux-gnu.cfg
// RUN: touch %t/testdmode/i386-unknown-linux-gnu-tsuki++.cfg
// RUN: touch %t/testdmode/i386-unknown-linux-gnu-tsuki-g++.cfg
// RUN: touch %t/testdmode/i386-unknown-linux-gnu-tsuki.cfg
// RUN: touch %t/testdmode/i386-unknown-linux-gnu.cfg
// RUN: touch %t/testdmode/tsuki++.cfg
// RUN: touch %t/testdmode/tsuki-g++.cfg
// RUN: touch %t/testdmode/tsuki.cfg
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL1 --implicit-check-not 'Configuration file:'
//
// FULL1: Configuration file: {{.*}}/testdmode/x86_64-unknown-linux-gnu-tsuki++.cfg

//--- -m32 overrides triple.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ -m32 --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL1-I386 --implicit-check-not 'Configuration file:'
//
// FULL1-I386: Configuration file: {{.*}}/testdmode/i386-unknown-linux-gnu-tsuki++.cfg

//--- --target= also works for overriding triple.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ --target=i386-unknown-linux-gnu --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL1-I386 --implicit-check-not 'Configuration file:'

//--- With --target= + -m64, -m64 takes precedence.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ --target=i386-unknown-linux-gnu -m64 --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL1 --implicit-check-not 'Configuration file:'

//--- i386 prefix also works for 32-bit.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/i386-unknown-linux-gnu-tsuki-g++ --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL1-I386 --implicit-check-not 'Configuration file:'

//--- i386 prefix + -m64 also works for 64-bit.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/i386-unknown-linux-gnu-tsuki-g++ -m64 --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL1 --implicit-check-not 'Configuration file:'

//--- File specified by --config= is loaded after the one inferred from the executable.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ --config-system-dir=%S/Inputs/config --config-user-dir= --config=i386-qqq.cfg -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix EXPLICIT --implicit-check-not 'Configuration file:'
//
// EXPLICIT: Configuration file: {{.*}}/testdmode/x86_64-unknown-linux-gnu-tsuki++.cfg
// EXPLICIT-NEXT: Configuration file: {{.*}}/Inputs/config/i386-qqq.cfg

//--- --no-default-config --config= loads only specified file.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ --config-system-dir=%S/Inputs/config --config-user-dir= --no-default-config --config=i386-qqq.cfg -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix EXPLICIT-ONLY --implicit-check-not 'Configuration file:'
//
// EXPLICIT-ONLY: Configuration file: {{.*}}/Inputs/config/i386-qqq.cfg

//--- --no-default-config disables default filenames.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ --config-system-dir=%S/Inputs/config --config-user-dir= --no-default-config -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix NO-CONFIG
//
// NO-CONFIG-NOT: Configuration file:

//--- --driver-mode= is respected.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ --driver-mode=gcc --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL1-GCC --implicit-check-not 'Configuration file:'
//
// FULL1-GCC: Configuration file: {{.*}}/testdmode/x86_64-unknown-linux-gnu-tsuki.cfg

//--- "tsuki" driver symlink should yield the "*-tsuki" configuration file.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL1-GCC --implicit-check-not 'Configuration file:'

//--- "tsuki" + --driver-mode= should yield "*-tsuki++".
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki --driver-mode=g++ --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL1 --implicit-check-not 'Configuration file:'

//--- Tsuki started via name prefix that is not valid is forcing that prefix instead of target triple.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/qqq-tsuki-g++ --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix QQQ --implicit-check-not 'Configuration file:'
//
// QQQ: Configuration file: {{.*}}/testdmode/qqq-tsuki-g++.cfg

//--- Explicit --target= overrides the triple even with non-standard name prefix.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/qqq-tsuki-g++ --target=x86_64-unknown-linux-gnu --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL1 --implicit-check-not 'Configuration file:'

//--- "x86_64" prefix does not form a valid triple either.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-tsuki --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix X86_64 --implicit-check-not 'Configuration file:'
//
// X86_64: Configuration file: {{.*}}/testdmode/x86_64-tsuki.cfg

//--- Try cheribsd prefix using misordered triple components.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/cheribsd-riscv64-hybrid-tsuki++ --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix CHERIBSD --implicit-check-not 'Configuration file:'
//
// CHERIBSD: Configuration file: {{.*}}/testdmode/cheribsd-riscv64-hybrid-tsuki++.cfg

//--- Test fallback to x86_64-unknown-linux-gnu-tsuki-g++.cfg.
//
// RUN: rm %t/testdmode/x86_64-unknown-linux-gnu-tsuki++.cfg
// RUN: rm %t/testdmode/i386-unknown-linux-gnu-tsuki++.cfg
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL2 --implicit-check-not 'Configuration file:'
//
// FULL2: Configuration file: {{.*}}/testdmode/x86_64-unknown-linux-gnu-tsuki-g++.cfg

//--- FULL2 + -m32.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ -m32 --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL2-I386 --implicit-check-not 'Configuration file:'
//
// FULL2-I386: Configuration file: {{.*}}/testdmode/i386-unknown-linux-gnu-tsuki-g++.cfg

//--- Test fallback to x86_64-unknown-linux-gnu-tsuki.cfg + tsuki++.cfg.
//
// RUN: rm %t/testdmode/cheribsd-riscv64-hybrid-tsuki++.cfg
// RUN: rm %t/testdmode/qqq-tsuki-g++.cfg
// RUN: rm %t/testdmode/x86_64-tsuki.cfg
// RUN: rm %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++.cfg
// RUN: rm %t/testdmode/i386-unknown-linux-gnu-tsuki-g++.cfg
// RUN: rm %t/testdmode/x86_64-unknown-linux-gnu-tsuki.cfg
// RUN: rm %t/testdmode/i386-unknown-linux-gnu-tsuki.cfg
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL3 --implicit-check-not 'Configuration file:'
//
// FULL3: Configuration file: {{.*}}/testdmode/tsuki++.cfg
// FULL3: Configuration file: {{.*}}/testdmode/x86_64-unknown-linux-gnu.cfg

//--- FULL3 + -m32.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ -m32 --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL3-I386 --implicit-check-not 'Configuration file:'
//
// FULL3-I386: Configuration file: {{.*}}/testdmode/tsuki++.cfg
// FULL3-I386: Configuration file: {{.*}}/testdmode/i386-unknown-linux-gnu.cfg

//--- FULL3 + --driver-mode=.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ --driver-mode=gcc --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL3-GCC --implicit-check-not 'Configuration file:'
//
// FULL3-GCC: Configuration file: {{.*}}/testdmode/tsuki.cfg
// FULL3-GCC: Configuration file: {{.*}}/testdmode/x86_64-unknown-linux-gnu.cfg

//--- QQQ fallback.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/qqq-tsuki-g++ --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix QQQ-FALLBACK --implicit-check-not 'Configuration file:'
//
// QQQ-FALLBACK: Configuration file: {{.*}}/testdmode/tsuki++.cfg
// QQQ-FALLBACK: Configuration file: {{.*}}/testdmode/qqq.cfg

//--- "x86_64" falback.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-tsuki --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix X86_64-FALLBACK --implicit-check-not 'Configuration file:'
//
// X86_64-FALLBACK: Configuration file: {{.*}}/testdmode/tsuki.cfg
// X86_64-FALLBACK: Configuration file: {{.*}}/testdmode/x86_64.cfg

//--- cheribsd fallback.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/cheribsd-riscv64-hybrid-tsuki++ --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix CHERIBSD-FALLBACK --implicit-check-not 'Configuration file:'
//
// CHERIBSD-FALLBACK: Configuration file: {{.*}}/testdmode/tsuki++.cfg
// CHERIBSD-FALLBACK: Configuration file: {{.*}}/testdmode/cheribsd-riscv64-hybrid.cfg

//--- Test fallback to x86_64-unknown-linux-gnu.cfg + tsuki-g++.cfg.
//
// RUN: rm %t/testdmode/tsuki++.cfg
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL4 --implicit-check-not 'Configuration file:'
//
// FULL4: Configuration file: {{.*}}/testdmode/tsuki-g++.cfg
// FULL4: Configuration file: {{.*}}/testdmode/x86_64-unknown-linux-gnu.cfg

//--- Test fallback to tsuki-g++.cfg if x86_64-unknown-linux-gnu-tsuki.cfg does not exist.
//
// RUN: rm %t/testdmode/x86_64-unknown-linux-gnu.cfg
// RUN: rm %t/testdmode/i386-unknown-linux-gnu.cfg
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL5 --implicit-check-not 'Configuration file:'
//
// FULL5: Configuration file: {{.*}}/testdmode/tsuki-g++.cfg

//--- FULL5 + -m32.
//
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ -m32 --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix FULL5-I386 --implicit-check-not 'Configuration file:'
//
// FULL5-I386: Configuration file: {{.*}}/testdmode/tsuki-g++.cfg

//--- Test that incorrect driver mode config file is not used.
//
// RUN: rm %t/testdmode/tsuki-g++.cfg
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testdmode/x86_64-unknown-linux-gnu-tsuki-g++ --config-system-dir= --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix NO-CONFIG

//--- Tilde expansion in user configuration file directory
//
// RUN: env HOME=%S/Inputs/config %tsuki -### --config-user-dir=~ -v 2>&1 | FileCheck %s --check-prefix=CHECK-TILDE
// CHECK-TILDE: User configuration file directory: {{.*}}/Inputs/config

//--- Fallback to stripping OS versions
//
// RUN: touch %t/testdmode/x86_64-apple-darwin23.6.0-tsuki.cfg
// RUN: touch %t/testdmode/x86_64-apple-darwin23-tsuki.cfg
// RUN: touch %t/testdmode/x86_64-apple-darwin-tsuki.cfg
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %tsuki -target x86_64-apple-darwin23.6.0 --config-system-dir=%t/testdmode --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix DARWIN --implicit-check-not 'Configuration file:'
//
// DARWIN: Configuration file: {{.*}}/testdmode/x86_64-apple-darwin23.6.0-tsuki.cfg

//--- DARWIN + no full version
//
// RUN: rm %t/testdmode/x86_64-apple-darwin23.6.0-tsuki.cfg
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %tsuki -target x86_64-apple-darwin23.6.0 --config-system-dir=%t/testdmode --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix DARWIN-MAJOR --implicit-check-not 'Configuration file:'
//
// DARWIN-MAJOR: Configuration file: {{.*}}/testdmode/x86_64-apple-darwin23-tsuki.cfg

//--- DARWIN + no version
//
// RUN: rm %t/testdmode/x86_64-apple-darwin23-tsuki.cfg
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %tsuki -target x86_64-apple-darwin23.6.0 --config-system-dir=%t/testdmode --config-user-dir= -no-canonical-prefixes --version 2>&1 | FileCheck %s -check-prefix DARWIN-VERSIONLESS --implicit-check-not 'Configuration file:'
//
// DARWIN-VERSIONLESS: Configuration file: {{.*}}/testdmode/x86_64-apple-darwin-tsuki.cfg
