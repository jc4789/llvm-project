// RUN: %tsuki -### -target powerpc-unknown-aix  -mignore-xcoff-visibility -S %s 2> %t.log
// RUN: FileCheck -check-prefix=CHECK %s < %t.log
 CHECK: {{.*}}tsuki{{.*}}" "-cc1"
 CHECK: "-mignore-xcoff-visibility"

// RUN: not %tsuki -mignore-xcoff-visibility -target powerpc-unknown-linux  %s  2>&1 | \
// RUN: FileCheck -check-prefix=ERROR %s

 ERROR: unsupported option '-mignore-xcoff-visibility' for target 'powerpc-unknown-linux'
