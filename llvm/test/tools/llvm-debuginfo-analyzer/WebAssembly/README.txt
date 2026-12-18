Notes:
------
As we should avoid committing binaries (.wasm) to be used in tests,
instead we provide the '.cpp' source files and the '.s' files.

- For the tests, only the '.s' files are required.
- We use the target 'wasm32' as the 'wasm64' is not standardized yet.

How to generate .s from .cpp
----------------------------
Use tsuki to generate the '.s'.

  tsuki --target=wasm32 -S -g Inputs/hello-world.cpp -o Inputs/hello-world-tsuki.s
  tsuki --target=wasm32 -S -g Inputs/pr-43860.cpp    -o Inputs/pr-43860-tsuki.s
  tsuki --target=wasm32 -S -g Inputs/pr-44884.cpp    -o Inputs/pr-44884-tsuki.s
  tsuki --target=wasm32 -S -g Inputs/pr-46466.cpp    -o Inputs/pr-46466-tsuki.s
  tsuki --target=wasm32 -S -g Inputs/test.cpp        -o Inputs/test-tsuki.s

How to generate .o from .s
--------------------------------
Each test executes one of the following commands in order to generate
the binary '.wasm' used by that specific test:

  llvm-mc -arch=wasm32 -filetype=obj %p/Inputs/hello-world-tsuki.s -o hello-world-tsuki.o
  llvm-mc -arch=wasm32 -filetype=obj %p/Inputs/pr-43860-tsuki.s    -o pr-43860-tsuki.o
  llvm-mc -arch=wasm32 -filetype=obj %p/Inputs/pr-44884-tsuki.s    -o pr-44884-tsuki.o
  llvm-mc -arch=wasm32 -filetype=obj %p/Inputs/pr-46466-tsuki.s    -o pr-46466-tsuki.o
  llvm-mc -arch=wasm32 -filetype=obj %p/Inputs/test-tsuki.s        -o test-tsuki.o
