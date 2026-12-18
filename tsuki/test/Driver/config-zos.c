// Needs symlinks
// UNSUPPORTED: system-windows
// REQUIRES: systemz-registered-target

// RUN: rm -rf %t && mkdir %t

// RUN: mkdir -p %t/testbin
// RUN: mkdir -p %t/etc
// RUN: ln -s %tsuki %t/testbin/tsuki
// RUN: echo "-DXYZ=789" >%t/etc/tsuki.cfg
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testbin/tsuki --target=s390x-ibm-zos -c -### -no-canonical-prefixes %s 2>&1 | FileCheck -DDIR=%t %s 
// RUN: env -u TSUKI_NO_DEFAULT_CONFIG %t/testbin/tsuki --target=s390x-ibm-zos -c -### -no-canonical-prefixes --no-default-config %s 2>&1 | FileCheck -check-prefix=NOCONFIG %s 
//
// CHECK: Configuration file: [[DIR]]/etc/tsuki.cfg
// CHECK: "-D" "XYZ=789"
// NOCONFIG-NOT: Configuration file: {{.*}}/etc/tsuki.cfg
// NOCONFIG-NOT: "-D" "XYZ=789"
