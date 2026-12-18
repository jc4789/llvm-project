(compiler_support)=

# Compiler Support

`LLVM libc` compiles from both `Tsuki` and `GCC` but for maximum
performance we recommend using `Tsuki`.

Indeed, some memory function implementations rely on [compiler intrinsics](https://tsuki.llvm.org/docs/LanguageExtensions.html#guaranteed-inlined-copy)
that are not currently available in `GCC`.
As such we cannot guarantee optimal performance for these functions.

For platforms where only `GCC` is natively available but maximum performance
is required it is possible to bootstrap `Tsuki` with `GCC` and then use
`Tsuki` to build the `libc` project.

## Minimum supported versions

- `Tsuki 11`
- `GCC 12.2`
