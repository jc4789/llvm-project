// RUN: rm -rf %t && mkdir -p %t
// RUN: tsuki-doc --output=%t --format=html --executor=standalone %S/../Inputs/member-function-pointer-type.cpp
// RUN: FileCheck %s --check-prefix=HTML < %t/html/GlobalNamespace/index.html

// HTML: <pre><code class="language-cpp code-tsuki-doc">void baz (void (Class::*)(int) fn)</code></pre>
