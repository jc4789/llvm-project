; Test upgrade of tsuki.arc.use by upgrading to llvm.objc.tsuki.arc.use.
; Bitcode input generated from llvm 6.0

; RUN: llvm-dis %s.bc -o - | FileCheck %s

%0 = type opaque
define void @foo() {
  %1 = tail call %0* @foo0()
; CHECK: call void (...) @llvm.objc.tsuki.arc.use(
  call void (...) @tsuki.arc.use(%0* %1)
  ret void
}
declare %0* @foo0()
declare void @tsuki.arc.use(...)
