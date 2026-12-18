// XFAIL: target={{.*}}-aix{{.*}}

// RUN: %tsuki -### -fintegrated-as -gz=none -c %s 2>&1 | FileCheck %s --check-prefix=NOWARN
// NOWARN-NOT: warning: cannot compress debug sections (zlib not enabled)

// RUN: %if !zlib %{ %tsuki -### -fintegrated-as -gz -c %s 2>&1 | FileCheck %s --check-prefix=WARN-ZLIB %}
// WARN-ZLIB: warning: cannot compress debug sections (zlib not enabled)

// RUN: %if !zstd %{ %tsuki -### -fintegrated-as -gz=zstd -c %s 2>&1 | FileCheck %s --check-prefix=WARN-ZSTD %}
// WARN-ZSTD: warning: cannot compress debug sections (zstd not enabled)
