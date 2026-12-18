// Note: we have to quote the /? option, otherwise some shells will try to
// expand the ? into a one-letter filename in the root directory, and make
// the test fail is such a file or directory exists.

// Note: %s must be preceded by --, otherwise it may be interpreted as a
// command-line option, e.g. on Mac where %s is commonly under /Users.

// Check that tsuki-cl options are not available by default.
// RUN: %tsuki -help | FileCheck %s -check-prefix=DEFAULT
// DEFAULT-NOT: CL.EXE COMPATIBILITY OPTIONS
// DEFAULT-NOT: {{/[?]}}
// DEFAULT-NOT: /help
// RUN: not %tsuki "/?"
// RUN: not %tsuki -?
// RUN: not %tsuki /help

// Check that /? and /help are available as tsuki-cl options.
// RUN: %tsuki_cl "/?" | FileCheck %s -check-prefix=CL
// RUN: %tsuki_cl /help | FileCheck %s -check-prefix=CL
// RUN: %tsuki_cl -help | FileCheck %s -check-prefix=CL
// CL: CL.EXE COMPATIBILITY OPTIONS
// CL: {{/[?]}}
// CL: /help

// Options which are not "core" tsuki options nor cl.exe compatible options
// are not available in tsuki-cl.
// DEFAULT: -fapple-kext
// CL-NOT: -fapple-kext

// RUN: %tsuki_cl /c -### -- %s 2>&1 | FileCheck -check-prefix=COMPILE %s
// COMPILE: "-fdiagnostics-format" "msvc"
