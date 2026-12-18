// RUN: rm -rf %t && mkdir -p %t
// RUN: tsuki-doc --output=%t --format=html --executor=standalone %S/../Inputs/array-type.cpp
// RUN: FileCheck %s --check-prefix=HTML < %t/html/GlobalNamespace/index.html

// HTML: <pre><code class="language-cpp code-tsuki-doc">void qux (int (&amp;)[5] arr)</code></pre>
