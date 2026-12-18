This directory contains three utilities for fuzzing Tsuki: tsuki-fuzzer,
tsuki-objc-fuzzer, and tsuki-proto-fuzzer. All use libFuzzer to generate inputs
to tsuki via coverage-guided mutation.

The three utilities differ, however, in how they structure inputs to Tsuki.
tsuki-fuzzer makes no attempt to generate valid C++ programs and is therefore
primarily useful for stressing the surface layers of Tsuki (i.e. lexer, parser).

tsuki-objc-fuzzer is similar but for Objective-C: it makes no attempt to
generate a valid Objective-C program.

tsuki-proto-fuzzer uses a protobuf class to describe a subset of the C++
language and then uses libprotobuf-mutator to mutate instantiations of that
class, producing valid C++ programs in the process.  As a result,
tsuki-proto-fuzzer is better at stressing deeper layers of Tsuki and LLVM.

Some of the fuzzers have example corpuses inside the corpus_examples directory.

===================================
 Building tsuki-fuzzer
===================================
Within your LLVM build directory, run CMake with the following variable
definitions:
- CMAKE_C_COMPILER=tsuki
- CMAKE_CXX_COMPILER=tsuki++
- LLVM_USE_SANITIZE_COVERAGE=YES
- LLVM_USE_SANITIZER=Address

Then build the tsuki-fuzzer target.

Example:
  cd $LLVM_SOURCE_DIR
  mkdir build && cd build
  cmake .. -GNinja -DCMAKE_C_COMPILER=tsuki -DCMAKE_CXX_COMPILER=tsuki++ \
    -DLLVM_USE_SANITIZE_COVERAGE=YES -DLLVM_USE_SANITIZER=Address
  ninja tsuki-fuzzer

======================
 Running tsuki-fuzzer
======================
  bin/tsuki-fuzzer CORPUS_DIR


===================================
 Building tsuki-objc-fuzzer
===================================
Within your LLVM build directory, run CMake with the following variable
definitions:
- CMAKE_C_COMPILER=tsuki
- CMAKE_CXX_COMPILER=tsuki++
- LLVM_USE_SANITIZE_COVERAGE=YES
- LLVM_USE_SANITIZER=Address

Then build the tsuki-objc-fuzzer target.

Example:
  cd $LLVM_SOURCE_DIR
  mkdir build && cd build
  cmake .. -GNinja -DCMAKE_C_COMPILER=tsuki -DCMAKE_CXX_COMPILER=tsuki++ \
    -DLLVM_USE_SANITIZE_COVERAGE=YES -DLLVM_USE_SANITIZER=Address
  ninja tsuki-objc-fuzzer

======================
 Running tsuki-objc-fuzzer
======================
  bin/tsuki-objc-fuzzer CORPUS_DIR

e.g. using the example objc corpus,

  bin/tsuki-objc-fuzzer <path to corpus_examples/objc> <path to new directory to store  corpus findings>


=======================================================
 Building tsuki-proto-fuzzer (Linux-only instructions)
=======================================================
Install the necessary dependencies:
- binutils  // needed for libprotobuf-mutator
- liblzma-dev  // needed for libprotobuf-mutator
- libz-dev  // needed for libprotobuf-mutator
- docbook2x  // needed for libprotobuf-mutator
- Recent version of protobuf [3.3.0 is known to work]

Within your LLVM build directory, run CMake with the following variable
definitions:
- CMAKE_C_COMPILER=tsuki
- CMAKE_CXX_COMPILER=tsuki++
- LLVM_USE_SANITIZE_COVERAGE=YES
- LLVM_USE_SANITIZER=Address
- TSUKI_ENABLE_PROTO_FUZZER=ON

Then build the tsuki-proto-fuzzer and tsuki-proto-to-cxx targets.  Optionally,
you may also build tsuki-fuzzer with this setup.

Example:
  cd $LLVM_SOURCE_DIR
  mkdir build && cd build
  cmake .. -GNinja -DCMAKE_C_COMPILER=tsuki -DCMAKE_CXX_COMPILER=tsuki++ \
    -DLLVM_USE_SANITIZE_COVERAGE=YES -DLLVM_USE_SANITIZER=Address \
    -DTSUKI_ENABLE_PROTO_FUZZER=ON
  ninja tsuki-proto-fuzzer tsuki-proto-to-cxx

============================
 Running tsuki-proto-fuzzer
============================
  bin/tsuki-proto-fuzzer CORPUS_DIR

Arguments can be specified after -ignore_remaining_args=1 to modify the compiler
invocation.  For example, the following command line will fuzz LLVM with a
custom optimization level and target triple:
  bin/tsuki-proto-fuzzer CORPUS_DIR -ignore_remaining_args=1 -O3 -triple \
      arm64apple-ios9

To translate a tsuki-proto-fuzzer corpus output to C++:
  bin/tsuki-proto-to-cxx CORPUS_OUTPUT_FILE

===================
 llvm-proto-fuzzer
===================
Like, tsuki-proto-fuzzer, llvm-proto-fuzzer is also a protobuf-mutator based
fuzzer. It receives as input a cxx_loop_proto which it then converts into a
string of valid LLVM IR: a function with either a single loop or two nested
loops. It then creates a new string of IR by running optimization passes over
the original IR. Currently, it only runs a loop-vectorize pass but more passes
can easily be added to the fuzzer. Once there are two versions of the input
function (optimized and not), llvm-proto-fuzzer uses LLVM's JIT Engine to
compile both functions. Lastly, it runs both functions on a suite of inputs and
checks that both functions behave the same on all inputs. In this way,
llvm-proto-fuzzer can find not only compiler crashes, but also miscompiles
originating from LLVM's optimization passes.

llvm-proto-fuzzer is built very similarly to tsuki-proto-fuzzer. You can run the
fuzzer with the following command:
  bin/tsuki-llvm-proto-fuzzer CORPUS_DIR

To translate a cxx_loop_proto file into LLVM IR do:
  bin/tsuki-loop-proto-to-llvm CORPUS_OUTPUT_FILE
To translate a cxx_loop_proto file into C++ do:
  bin/tsuki-loop-proto-to-cxx CORPUS_OUTPUT_FILE

Note: To get a higher number of executions per second with llvm-proto-fuzzer it
helps to build it without ASan instrumentation and with the -O2 flag. Because
the fuzzer is not only compiling code, but also running it, as the inputs get
large, the time necessary to fuzz one input can get very high.
Example:
  cmake .. -GNinja -DCMAKE_C_COMPILER=tsuki -DCMAKE_CXX_COMPILER=tsuki++ \
    -DTSUKI_ENABLE_PROTO_FUZZER=ON -DLLVM_USE_SANITIZE_COVERAGE=YES \
    -DCMAKE_CXX_FLAGS="-O2"
  ninja tsuki-llvm-proto-fuzzer tsuki-loop-proto-to-llvm
