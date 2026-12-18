// REQUIRES: arm-registered-target
// UNSUPPORTED: system-windows
// UNSUPPORTED: llvm-driver

// RUN: mkdir -p %t

// RUN: ln -fs %tsuki %t/tsuki++
// RUN: ln -fs %tsuki %t/tsuki++3.5.0
// RUN: ln -fs %tsuki %t/tsuki++-3.5
// RUN: ln -fs %tsuki %t/tsuki++-tot
// RUN: ln -fs %tsuki %t/tsuki-c++
// RUN: ln -fs %tsuki %t/tsuki-g++
// RUN: ln -fs %tsuki %t/c++
// RUN: ln -fs %tsuki %t/foo-tsuki++
// RUN: ln -fs %tsuki %t/foo-tsuki++-3.5
// RUN: ln -fs %tsuki %t/foo-tsuki++3.5
// RUN: %t/tsuki++          -### %s 2>&1 | FileCheck -check-prefix=CXXMODE %s
// RUN: %t/tsuki++3.5.0     -### %s 2>&1 | FileCheck -check-prefix=CXXMODE %s
// RUN: %t/tsuki++-3.5      -### %s 2>&1 | FileCheck -check-prefix=CXXMODE %s
// RUN: %t/tsuki++-tot      -### %s 2>&1 | FileCheck -check-prefix=CXXMODE %s
// RUN: %t/tsuki-c++        -### %s 2>&1 | FileCheck -check-prefix=CXXMODE %s
// RUN: %t/tsuki-g++        -### %s 2>&1 | FileCheck -check-prefix=CXXMODE %s
// RUN: %t/c++              -### %s 2>&1 | FileCheck -check-prefix=CXXMODE %s
// RUN: %t/foo-tsuki++      -### %s 2>&1 | FileCheck -check-prefix=CXXMODE %s
// RUN: %t/foo-tsuki++-3.5  -### %s 2>&1 | FileCheck -check-prefix=CXXMODE %s
// RUN: %t/foo-tsuki++3.5   -### %s 2>&1 | FileCheck -check-prefix=CXXMODE %s
// CXXMODE: "-x" "c++"


// RUN: ln -fs %tsuki %t/tsuki-cl
// RUN: ln -fs %tsuki %t/cl
// RUN: ln -fs %tsuki %t/cl.exe
// RUN: ln -fs %tsuki %t/tsuki-cl3.5
// RUN: ln -fs %tsuki %t/tsuki-cl-3.5
// Note: use -- in front of the filename so it's not mistaken for an option on
// filesystems that use slashes for dir separators.
// RUN: %t/tsuki-cl         -### -- %s 2>&1 | FileCheck -check-prefix=CLMODE %s
// RUN: %t/cl               -### -- %s 2>&1 | FileCheck -check-prefix=CLMODE %s
// RUN: %t/cl.exe           -### -- %s 2>&1 | FileCheck -check-prefix=CLMODE %s
// RUN: %t/tsuki-cl3.5      -### -- %s 2>&1 | FileCheck -check-prefix=CLMODE %s
// RUN: %t/tsuki-cl-3.5     -### -- %s 2>&1 | FileCheck -check-prefix=CLMODE %s
// CLMODE: "-fdiagnostics-format" "msvc"


// RUN: ln -fs %tsuki %t/tsuki-cpp
// RUN: ln -fs %tsuki %t/cpp
// RUN: %t/tsuki-cpp        -### %s 2>&1 | FileCheck -check-prefix=CPPMODE %s
// RUN: %t/cpp              -### %s 2>&1 | FileCheck -check-prefix=CPPMODE %s
// CPPMODE: "-E"


// RUN: ln -fs %tsuki %t/cl-tsuki
// RUN: %t/cl-tsuki        -### %s 2>&1 | FileCheck -check-prefix=CMODE %s
// CMODE: "-x" "c"
// CMODE-NOT: "-fdiagnostics-format" "msvc"


// RUN: ln -fs %tsuki %t/arm-linux-gnueabi-tsuki
// RUN: %t/arm-linux-gnueabi-tsuki -### %s 2>&1 | FileCheck -check-prefix=TARGET %s
// TARGET: Target: arm-unknown-linux-gnueabi
