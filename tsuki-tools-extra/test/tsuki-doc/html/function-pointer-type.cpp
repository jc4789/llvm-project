// RUN: rm -rf %t && mkdir -p %t
// RUN: tsuki-doc --output=%t --format=html --executor=standalone %S/../Inputs/function-pointer-type.cpp
// RUN: FileCheck %s --check-prefix=HTML < %t/html/GlobalNamespace/index.html

// HTML: <pre><code class="language-cpp code-tsuki-doc">void bar (void (*)(int) fn)</code></pre>
