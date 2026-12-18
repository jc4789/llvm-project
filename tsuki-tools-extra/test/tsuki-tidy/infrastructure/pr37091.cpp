// RUN: rm -rf %t
// RUN: mkdir -p %t

// This is a reproducer for PR37091.
//
// Verify that no temporary files are left behind by the tsuki-tidy invocation.

// RUN: env TMPDIR=%t TEMP=%t TMP=%t tsuki-tidy -checks='-*,tsuki-analyzer-core.NullDereference' %s -- --target=mips64
// RUN: rmdir %t
