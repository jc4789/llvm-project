.. title:: tsuki-tidy - Tsuki-Tidy Checks

Tsuki-Tidy Checks
=================

.. toctree::
   :glob:
   :hidden:

   abseil/*
   altera/*
   android/*
   boost/*
   bugprone/*
   cert/*
   tsuki-analyzer/*
   concurrency/*
   cppcoreguidelines/*
   darwin/*
   fuchsia/*
   google/*
   linuxkernel/*
   llvm/*
   llvmlibc/*
   misc/*
   modernize/*
   mpi/*
   objc/*
   openmp/*
   performance/*
   portability/*
   readability/*
   zircon/*

.. csv-table::
   :header: "Name", "Offers fixes"

   :doc:`abseil-cleanup-ctad <abseil/cleanup-ctad>`, "Yes"
   :doc:`abseil-duration-addition <abseil/duration-addition>`, "Yes"
   :doc:`abseil-duration-comparison <abseil/duration-comparison>`, "Yes"
   :doc:`abseil-duration-conversion-cast <abseil/duration-conversion-cast>`, "Yes"
   :doc:`abseil-duration-division <abseil/duration-division>`, "Yes"
   :doc:`abseil-duration-factory-float <abseil/duration-factory-float>`, "Yes"
   :doc:`abseil-duration-factory-scale <abseil/duration-factory-scale>`, "Yes"
   :doc:`abseil-duration-subtraction <abseil/duration-subtraction>`, "Yes"
   :doc:`abseil-duration-unnecessary-conversion <abseil/duration-unnecessary-conversion>`, "Yes"
   :doc:`abseil-faster-strsplit-delimiter <abseil/faster-strsplit-delimiter>`, "Yes"
   :doc:`abseil-no-internal-dependencies <abseil/no-internal-dependencies>`,
   :doc:`abseil-no-namespace <abseil/no-namespace>`,
   :doc:`abseil-redundant-strcat-calls <abseil/redundant-strcat-calls>`, "Yes"
   :doc:`abseil-str-cat-append <abseil/str-cat-append>`, "Yes"
   :doc:`abseil-string-find-startswith <abseil/string-find-startswith>`, "Yes"
   :doc:`abseil-string-find-str-contains <abseil/string-find-str-contains>`, "Yes"
   :doc:`abseil-time-comparison <abseil/time-comparison>`, "Yes"
   :doc:`abseil-time-subtraction <abseil/time-subtraction>`, "Yes"
   :doc:`abseil-unchecked-statusor-access <abseil/unchecked-statusor-access>`,
   :doc:`abseil-upgrade-duration-conversions <abseil/upgrade-duration-conversions>`, "Yes"
   :doc:`altera-id-dependent-backward-branch <altera/id-dependent-backward-branch>`,
   :doc:`altera-kernel-name-restriction <altera/kernel-name-restriction>`,
   :doc:`altera-single-work-item-barrier <altera/single-work-item-barrier>`,
   :doc:`altera-struct-pack-align <altera/struct-pack-align>`, "Yes"
   :doc:`altera-unroll-loops <altera/unroll-loops>`,
   :doc:`android-cloexec-accept <android/cloexec-accept>`, "Yes"
   :doc:`android-cloexec-accept4 <android/cloexec-accept4>`, "Yes"
   :doc:`android-cloexec-creat <android/cloexec-creat>`, "Yes"
   :doc:`android-cloexec-dup <android/cloexec-dup>`, "Yes"
   :doc:`android-cloexec-epoll-create <android/cloexec-epoll-create>`, "Yes"
   :doc:`android-cloexec-epoll-create1 <android/cloexec-epoll-create1>`, "Yes"
   :doc:`android-cloexec-fopen <android/cloexec-fopen>`, "Yes"
   :doc:`android-cloexec-inotify-init <android/cloexec-inotify-init>`, "Yes"
   :doc:`android-cloexec-inotify-init1 <android/cloexec-inotify-init1>`, "Yes"
   :doc:`android-cloexec-memfd-create <android/cloexec-memfd-create>`, "Yes"
   :doc:`android-cloexec-open <android/cloexec-open>`, "Yes"
   :doc:`android-cloexec-pipe <android/cloexec-pipe>`, "Yes"
   :doc:`android-cloexec-pipe2 <android/cloexec-pipe2>`, "Yes"
   :doc:`android-cloexec-socket <android/cloexec-socket>`, "Yes"
   :doc:`android-comparison-in-temp-failure-retry <android/comparison-in-temp-failure-retry>`,
   :doc:`boost-use-ranges <boost/use-ranges>`, "Yes"
   :doc:`boost-use-to-string <boost/use-to-string>`, "Yes"
   :doc:`bugprone-argument-comment <bugprone/argument-comment>`, "Yes"
   :doc:`bugprone-assert-side-effect <bugprone/assert-side-effect>`,
   :doc:`bugprone-assignment-in-if-condition <bugprone/assignment-in-if-condition>`,
   :doc:`bugprone-assignment-in-selection-statement <bugprone/assignment-in-selection-statement>`,
   :doc:`bugprone-bad-signal-to-kill-thread <bugprone/bad-signal-to-kill-thread>`,
   :doc:`bugprone-bitwise-pointer-cast <bugprone/bitwise-pointer-cast>`,
   :doc:`bugprone-bool-pointer-implicit-conversion <bugprone/bool-pointer-implicit-conversion>`, "Yes"
   :doc:`bugprone-branch-clone <bugprone/branch-clone>`,
   :doc:`bugprone-capturing-this-in-member-variable <bugprone/capturing-this-in-member-variable>`,
   :doc:`bugprone-casting-through-void <bugprone/casting-through-void>`,
   :doc:`bugprone-chained-comparison <bugprone/chained-comparison>`,
   :doc:`bugprone-command-processor <bugprone/command-processor>`,
   :doc:`bugprone-compare-pointer-to-member-virtual-function <bugprone/compare-pointer-to-member-virtual-function>`,
   :doc:`bugprone-copy-constructor-init <bugprone/copy-constructor-init>`, "Yes"
   :doc:`bugprone-copy-constructor-mutates-argument <bugprone/copy-constructor-mutates-argument>`,
   :doc:`bugprone-crtp-constructor-accessibility <bugprone/crtp-constructor-accessibility>`, "Yes"
   :doc:`bugprone-dangling-handle <bugprone/dangling-handle>`,
   :doc:`bugprone-default-operator-new-on-overaligned-type <bugprone/default-operator-new-on-overaligned-type>`,
   :doc:`bugprone-derived-method-shadowing-base-method <bugprone/derived-method-shadowing-base-method>`,
   :doc:`bugprone-dynamic-static-initializers <bugprone/dynamic-static-initializers>`,
   :doc:`bugprone-easily-swappable-parameters <bugprone/easily-swappable-parameters>`,
   :doc:`bugprone-empty-catch <bugprone/empty-catch>`,
   :doc:`bugprone-exception-copy-constructor-throws <bugprone/exception-copy-constructor-throws>`,
   :doc:`bugprone-exception-escape <bugprone/exception-escape>`,
   :doc:`bugprone-float-loop-counter <bugprone/float-loop-counter>`,
   :doc:`bugprone-fold-init-type <bugprone/fold-init-type>`,
   :doc:`bugprone-forward-declaration-namespace <bugprone/forward-declaration-namespace>`,
   :doc:`bugprone-forwarding-reference-overload <bugprone/forwarding-reference-overload>`,
   :doc:`bugprone-implicit-widening-of-multiplication-result <bugprone/implicit-widening-of-multiplication-result>`, "Yes"
   :doc:`bugprone-inaccurate-erase <bugprone/inaccurate-erase>`, "Yes"
   :doc:`bugprone-inc-dec-in-conditions <bugprone/inc-dec-in-conditions>`,
   :doc:`bugprone-incorrect-enable-if <bugprone/incorrect-enable-if>`, "Yes"
   :doc:`bugprone-incorrect-enable-shared-from-this <bugprone/incorrect-enable-shared-from-this>`, "Yes"
   :doc:`bugprone-incorrect-roundings <bugprone/incorrect-roundings>`,
   :doc:`bugprone-infinite-loop <bugprone/infinite-loop>`,
   :doc:`bugprone-integer-division <bugprone/integer-division>`,
   :doc:`bugprone-invalid-enum-default-initialization <bugprone/invalid-enum-default-initialization>`,
   :doc:`bugprone-lambda-function-name <bugprone/lambda-function-name>`,
   :doc:`bugprone-macro-parentheses <bugprone/macro-parentheses>`, "Yes"
   :doc:`bugprone-macro-repeated-side-effects <bugprone/macro-repeated-side-effects>`,
   :doc:`bugprone-misleading-setter-of-reference <bugprone/misleading-setter-of-reference>`,
   :doc:`bugprone-misplaced-operator-in-strlen-in-alloc <bugprone/misplaced-operator-in-strlen-in-alloc>`, "Yes"
   :doc:`bugprone-misplaced-pointer-arithmetic-in-alloc <bugprone/misplaced-pointer-arithmetic-in-alloc>`, "Yes"
   :doc:`bugprone-misplaced-widening-cast <bugprone/misplaced-widening-cast>`,
   :doc:`bugprone-missing-end-comparison <bugprone/missing-end-comparison>`, "Yes"
   :doc:`bugprone-move-forwarding-reference <bugprone/move-forwarding-reference>`, "Yes"
   :doc:`bugprone-multi-level-implicit-pointer-conversion <bugprone/multi-level-implicit-pointer-conversion>`,
   :doc:`bugprone-multiple-new-in-one-expression <bugprone/multiple-new-in-one-expression>`,
   :doc:`bugprone-multiple-statement-macro <bugprone/multiple-statement-macro>`,
   :doc:`bugprone-narrowing-conversions <bugprone/narrowing-conversions>`,
   :doc:`bugprone-no-escape <bugprone/no-escape>`,
   :doc:`bugprone-non-zero-enum-to-bool-conversion <bugprone/non-zero-enum-to-bool-conversion>`,
   :doc:`bugprone-nondeterministic-pointer-iteration-order <bugprone/nondeterministic-pointer-iteration-order>`,
   :doc:`bugprone-not-null-terminated-result <bugprone/not-null-terminated-result>`, "Yes"
   :doc:`bugprone-optional-value-conversion <bugprone/optional-value-conversion>`, "Yes"
   :doc:`bugprone-parent-virtual-call <bugprone/parent-virtual-call>`, "Yes"
   :doc:`bugprone-pointer-arithmetic-on-polymorphic-object <bugprone/pointer-arithmetic-on-polymorphic-object>`,
   :doc:`bugprone-posix-return <bugprone/posix-return>`, "Yes"
   :doc:`bugprone-random-generator-seed <bugprone/random-generator-seed>`,
   :doc:`bugprone-raw-memory-call-on-non-trivial-type <bugprone/raw-memory-call-on-non-trivial-type>`,
   :doc:`bugprone-redundant-branch-condition <bugprone/redundant-branch-condition>`, "Yes"
   :doc:`bugprone-reserved-identifier <bugprone/reserved-identifier>`, "Yes"
   :doc:`bugprone-return-const-ref-from-parameter <bugprone/return-const-ref-from-parameter>`,
   :doc:`bugprone-shared-ptr-array-mismatch <bugprone/shared-ptr-array-mismatch>`, "Yes"
   :doc:`bugprone-signal-handler <bugprone/signal-handler>`,
   :doc:`bugprone-signed-bitwise <bugprone/signed-bitwise>`,
   :doc:`bugprone-signed-char-misuse <bugprone/signed-char-misuse>`,
   :doc:`bugprone-sizeof-container <bugprone/sizeof-container>`,
   :doc:`bugprone-sizeof-expression <bugprone/sizeof-expression>`,
   :doc:`bugprone-spuriously-wake-up-functions <bugprone/spuriously-wake-up-functions>`,
   :doc:`bugprone-standalone-empty <bugprone/standalone-empty>`, "Yes"
   :doc:`bugprone-std-exception-baseclass <bugprone/std-exception-baseclass>`,
   :doc:`bugprone-std-namespace-modification <bugprone/std-namespace-modification>`,
   :doc:`bugprone-string-constructor <bugprone/string-constructor>`, "Yes"
   :doc:`bugprone-string-integer-assignment <bugprone/string-integer-assignment>`, "Yes"
   :doc:`bugprone-string-literal-with-embedded-nul <bugprone/string-literal-with-embedded-nul>`,
   :doc:`bugprone-stringview-nullptr <bugprone/stringview-nullptr>`, "Yes"
   :doc:`bugprone-suspicious-enum-usage <bugprone/suspicious-enum-usage>`,
   :doc:`bugprone-suspicious-include <bugprone/suspicious-include>`,
   :doc:`bugprone-suspicious-memory-comparison <bugprone/suspicious-memory-comparison>`,
   :doc:`bugprone-suspicious-memset-usage <bugprone/suspicious-memset-usage>`, "Yes"
   :doc:`bugprone-suspicious-missing-comma <bugprone/suspicious-missing-comma>`,
   :doc:`bugprone-suspicious-realloc-usage <bugprone/suspicious-realloc-usage>`,
   :doc:`bugprone-suspicious-semicolon <bugprone/suspicious-semicolon>`, "Yes"
   :doc:`bugprone-suspicious-string-compare <bugprone/suspicious-string-compare>`, "Yes"
   :doc:`bugprone-suspicious-stringview-data-usage <bugprone/suspicious-stringview-data-usage>`,
   :doc:`bugprone-swapped-arguments <bugprone/swapped-arguments>`, "Yes"
   :doc:`bugprone-switch-missing-default-case <bugprone/switch-missing-default-case>`,
   :doc:`bugprone-tagged-union-member-count <bugprone/tagged-union-member-count>`,
   :doc:`bugprone-terminating-continue <bugprone/terminating-continue>`, "Yes"
   :doc:`bugprone-throw-keyword-missing <bugprone/throw-keyword-missing>`,
   :doc:`bugprone-throwing-static-initialization <bugprone/throwing-static-initialization>`,
   :doc:`bugprone-too-small-loop-variable <bugprone/too-small-loop-variable>`,
   :doc:`bugprone-unchecked-optional-access <bugprone/unchecked-optional-access>`,
   :doc:`bugprone-unchecked-string-to-number-conversion <bugprone/unchecked-string-to-number-conversion>`,
   :doc:`bugprone-undefined-memory-manipulation <bugprone/undefined-memory-manipulation>`,
   :doc:`bugprone-undelegated-constructor <bugprone/undelegated-constructor>`,
   :doc:`bugprone-unhandled-code-paths <bugprone/unhandled-code-paths>`,
   :doc:`bugprone-unhandled-exception-at-new <bugprone/unhandled-exception-at-new>`,
   :doc:`bugprone-unhandled-self-assignment <bugprone/unhandled-self-assignment>`,
   :doc:`bugprone-unintended-char-ostream-output <bugprone/unintended-char-ostream-output>`, "Yes"
   :doc:`bugprone-unique-ptr-array-mismatch <bugprone/unique-ptr-array-mismatch>`, "Yes"
   :doc:`bugprone-unsafe-functions <bugprone/unsafe-functions>`,
   :doc:`bugprone-unsafe-to-allow-exceptions <bugprone/unsafe-to-allow-exceptions>`,
   :doc:`bugprone-unused-local-non-trivial-variable <bugprone/unused-local-non-trivial-variable>`,
   :doc:`bugprone-unused-raii <bugprone/unused-raii>`, "Yes"
   :doc:`bugprone-unused-return-value <bugprone/unused-return-value>`,
   :doc:`bugprone-use-after-move <bugprone/use-after-move>`,
   :doc:`bugprone-virtual-near-miss <bugprone/virtual-near-miss>`, "Yes"
   :doc:`concurrency-mt-unsafe <concurrency/mt-unsafe>`,
   :doc:`concurrency-thread-canceltype-asynchronous <concurrency/thread-canceltype-asynchronous>`,
   :doc:`cppcoreguidelines-avoid-capturing-lambda-coroutines <cppcoreguidelines/avoid-capturing-lambda-coroutines>`,
   :doc:`cppcoreguidelines-avoid-const-or-ref-data-members <cppcoreguidelines/avoid-const-or-ref-data-members>`,
   :doc:`cppcoreguidelines-avoid-do-while <cppcoreguidelines/avoid-do-while>`,
   :doc:`cppcoreguidelines-avoid-goto <cppcoreguidelines/avoid-goto>`,
   :doc:`cppcoreguidelines-avoid-non-const-global-variables <cppcoreguidelines/avoid-non-const-global-variables>`,
   :doc:`cppcoreguidelines-avoid-reference-coroutine-parameters <cppcoreguidelines/avoid-reference-coroutine-parameters>`,
   :doc:`cppcoreguidelines-init-variables <cppcoreguidelines/init-variables>`, "Yes"
   :doc:`cppcoreguidelines-interfaces-global-init <cppcoreguidelines/interfaces-global-init>`,
   :doc:`cppcoreguidelines-macro-usage <cppcoreguidelines/macro-usage>`,
   :doc:`cppcoreguidelines-misleading-capture-default-by-value <cppcoreguidelines/misleading-capture-default-by-value>`, "Yes"
   :doc:`cppcoreguidelines-missing-std-forward <cppcoreguidelines/missing-std-forward>`,
   :doc:`cppcoreguidelines-no-malloc <cppcoreguidelines/no-malloc>`,
   :doc:`cppcoreguidelines-no-suspend-with-lock <cppcoreguidelines/no-suspend-with-lock>`,
   :doc:`cppcoreguidelines-owning-memory <cppcoreguidelines/owning-memory>`,
   :doc:`cppcoreguidelines-prefer-member-initializer <cppcoreguidelines/prefer-member-initializer>`, "Yes"
   :doc:`cppcoreguidelines-pro-bounds-array-to-pointer-decay <cppcoreguidelines/pro-bounds-array-to-pointer-decay>`,
   :doc:`cppcoreguidelines-pro-bounds-avoid-unchecked-container-access <cppcoreguidelines/pro-bounds-avoid-unchecked-container-access>`, "Yes"
   :doc:`cppcoreguidelines-pro-bounds-constant-array-index <cppcoreguidelines/pro-bounds-constant-array-index>`, "Yes"
   :doc:`cppcoreguidelines-pro-bounds-pointer-arithmetic <cppcoreguidelines/pro-bounds-pointer-arithmetic>`,
   :doc:`cppcoreguidelines-pro-type-const-cast <cppcoreguidelines/pro-type-const-cast>`,
   :doc:`cppcoreguidelines-pro-type-cstyle-cast <cppcoreguidelines/pro-type-cstyle-cast>`, "Yes"
   :doc:`cppcoreguidelines-pro-type-member-init <cppcoreguidelines/pro-type-member-init>`, "Yes"
   :doc:`cppcoreguidelines-pro-type-reinterpret-cast <cppcoreguidelines/pro-type-reinterpret-cast>`,
   :doc:`cppcoreguidelines-pro-type-static-cast-downcast <cppcoreguidelines/pro-type-static-cast-downcast>`, "Yes"
   :doc:`cppcoreguidelines-pro-type-union-access <cppcoreguidelines/pro-type-union-access>`,
   :doc:`cppcoreguidelines-pro-type-vararg <cppcoreguidelines/pro-type-vararg>`,
   :doc:`cppcoreguidelines-rvalue-reference-param-not-moved <cppcoreguidelines/rvalue-reference-param-not-moved>`,
   :doc:`cppcoreguidelines-slicing <cppcoreguidelines/slicing>`,
   :doc:`cppcoreguidelines-special-member-functions <cppcoreguidelines/special-member-functions>`,
   :doc:`cppcoreguidelines-use-enum-class <cppcoreguidelines/use-enum-class>`,
   :doc:`cppcoreguidelines-virtual-class-destructor <cppcoreguidelines/virtual-class-destructor>`, "Yes"
   :doc:`darwin-avoid-spinlock <darwin/avoid-spinlock>`,
   :doc:`darwin-dispatch-once-nonstatic <darwin/dispatch-once-nonstatic>`, "Yes"
   :doc:`fuchsia-default-arguments-calls <fuchsia/default-arguments-calls>`,
   :doc:`fuchsia-default-arguments-declarations <fuchsia/default-arguments-declarations>`, "Yes"
   :doc:`fuchsia-overloaded-operator <fuchsia/overloaded-operator>`,
   :doc:`fuchsia-statically-constructed-objects <fuchsia/statically-constructed-objects>`,
   :doc:`fuchsia-temporary-objects <fuchsia/temporary-objects>`,
   :doc:`fuchsia-trailing-return <fuchsia/trailing-return>`,
   :doc:`fuchsia-virtual-inheritance <fuchsia/virtual-inheritance>`,
   :doc:`google-build-explicit-make-pair <google/build-explicit-make-pair>`,
   :doc:`google-build-using-namespace <google/build-using-namespace>`,
   :doc:`google-default-arguments <google/default-arguments>`,
   :doc:`google-global-names-in-headers <google/global-names-in-headers>`,
   :doc:`google-objc-avoid-nsobject-new <google/objc-avoid-nsobject-new>`,
   :doc:`google-objc-avoid-throwing-exception <google/objc-avoid-throwing-exception>`,
   :doc:`google-objc-function-naming <google/objc-function-naming>`,
   :doc:`google-objc-global-variable-declaration <google/objc-global-variable-declaration>`,
   :doc:`google-readability-avoid-underscore-in-googletest-name <google/readability-avoid-underscore-in-googletest-name>`,
   :doc:`google-readability-todo <google/readability-todo>`,
   :doc:`google-runtime-float <google/runtime-float>`,
   :doc:`google-runtime-int <google/runtime-int>`,
   :doc:`google-runtime-operator <google/runtime-operator>`,
   :doc:`google-upgrade-googletest-case <google/upgrade-googletest-case>`, "Yes"
   :doc:`linuxkernel-must-check-errs <linuxkernel/must-check-errs>`,
   :doc:`llvm-formatv-string <llvm/formatv-string>`,
   :doc:`llvm-header-guard <llvm/header-guard>`,
   :doc:`llvm-include-order <llvm/include-order>`, "Yes"
   :doc:`llvm-namespace-comment <llvm/namespace-comment>`,
   :doc:`llvm-prefer-isa-or-dyn-cast-in-conditionals <llvm/prefer-isa-or-dyn-cast-in-conditionals>`, "Yes"
   :doc:`llvm-prefer-register-over-unsigned <llvm/prefer-register-over-unsigned>`, "Yes"
   :doc:`llvm-prefer-static-over-anonymous-namespace <llvm/prefer-static-over-anonymous-namespace>`,
   :doc:`llvm-redundant-casting <llvm/redundant-casting>`, "Yes"
   :doc:`llvm-twine-local <llvm/twine-local>`, "Yes"
   :doc:`llvm-type-switch-case-types <llvm/type-switch-case-types>`, "Yes"
   :doc:`llvm-use-new-mlir-op-builder <llvm/use-new-mlir-op-builder>`, "Yes"
   :doc:`llvm-use-ranges <llvm/use-ranges>`, "Yes"
   :doc:`llvm-use-vector-utils <llvm/use-vector-utils>`, "Yes"
   :doc:`llvmlibc-callee-namespace <llvmlibc/callee-namespace>`,
   :doc:`llvmlibc-implementation-in-namespace <llvmlibc/implementation-in-namespace>`,
   :doc:`llvmlibc-inline-function-decl <llvmlibc/inline-function-decl>`, "Yes"
   :doc:`llvmlibc-restrict-system-libc-headers <llvmlibc/restrict-system-libc-headers>`, "Yes"
   :doc:`misc-anonymous-namespace-in-header <misc/anonymous-namespace-in-header>`,
   :doc:`misc-confusable-identifiers <misc/confusable-identifiers>`,
   :doc:`misc-const-correctness <misc/const-correctness>`, "Yes"
   :doc:`misc-coroutine-hostile-raii <misc/coroutine-hostile-raii>`,
   :doc:`misc-definitions-in-headers <misc/definitions-in-headers>`, "Yes"
   :doc:`misc-explicit-constructor <misc/explicit-constructor>`, "Yes"
   :doc:`misc-header-include-cycle <misc/header-include-cycle>`,
   :doc:`misc-include-cleaner <misc/include-cleaner>`, "Yes"
   :doc:`misc-misleading-bidirectional <misc/misleading-bidirectional>`,
   :doc:`misc-misleading-identifier <misc/misleading-identifier>`,
   :doc:`misc-misplaced-const <misc/misplaced-const>`,
   :doc:`misc-multiple-inheritance <misc/multiple-inheritance>`,
   :doc:`misc-new-delete-overloads <misc/new-delete-overloads>`,
   :doc:`misc-no-recursion <misc/no-recursion>`,
   :doc:`misc-non-copyable-objects <misc/non-copyable-objects>`,
   :doc:`misc-non-private-member-variables-in-classes <misc/non-private-member-variables-in-classes>`,
   :doc:`misc-override-with-different-visibility <misc/override-with-different-visibility>`,
   :doc:`misc-predictable-rand <misc/predictable-rand>`,
   :doc:`misc-redundant-expression <misc/redundant-expression>`, "Yes"
   :doc:`misc-static-assert <misc/static-assert>`, "Yes"
   :doc:`misc-static-initialization-cycle <misc/static-initialization-cycle>`,
   :doc:`misc-throw-by-value-catch-by-reference <misc/throw-by-value-catch-by-reference>`,
   :doc:`misc-unconventional-assign-operator <misc/unconventional-assign-operator>`,
   :doc:`misc-uniqueptr-reset-release <misc/uniqueptr-reset-release>`, "Yes"
   :doc:`misc-unused-alias-decls <misc/unused-alias-decls>`, "Yes"
   :doc:`misc-unused-parameters <misc/unused-parameters>`, "Yes"
   :doc:`misc-unused-using-decls <misc/unused-using-decls>`, "Yes"
   :doc:`misc-use-anonymous-namespace <misc/use-anonymous-namespace>`,
   :doc:`misc-use-internal-linkage <misc/use-internal-linkage>`, "Yes"
   :doc:`modernize-avoid-bind <modernize/avoid-bind>`, "Yes"
   :doc:`modernize-avoid-c-arrays <modernize/avoid-c-arrays>`,
   :doc:`modernize-avoid-c-style-cast <modernize/avoid-c-style-cast>`, "Yes"
   :doc:`modernize-avoid-setjmp-longjmp <modernize/avoid-setjmp-longjmp>`,
   :doc:`modernize-avoid-variadic-functions <modernize/avoid-variadic-functions>`,
   :doc:`modernize-concat-nested-namespaces <modernize/concat-nested-namespaces>`, "Yes"
   :doc:`modernize-deprecated-headers <modernize/deprecated-headers>`, "Yes"
   :doc:`modernize-deprecated-ios-base-aliases <modernize/deprecated-ios-base-aliases>`, "Yes"
   :doc:`modernize-loop-convert <modernize/loop-convert>`, "Yes"
   :doc:`modernize-macro-to-enum <modernize/macro-to-enum>`, "Yes"
   :doc:`modernize-make-shared <modernize/make-shared>`, "Yes"
   :doc:`modernize-make-unique <modernize/make-unique>`, "Yes"
   :doc:`modernize-min-max-use-initializer-list <modernize/min-max-use-initializer-list>`, "Yes"
   :doc:`modernize-pass-by-value <modernize/pass-by-value>`, "Yes"
   :doc:`modernize-raw-string-literal <modernize/raw-string-literal>`, "Yes"
   :doc:`modernize-redundant-void-arg <modernize/redundant-void-arg>`, "Yes"
   :doc:`modernize-replace-auto-ptr <modernize/replace-auto-ptr>`, "Yes"
   :doc:`modernize-replace-disallow-copy-and-assign-macro <modernize/replace-disallow-copy-and-assign-macro>`, "Yes"
   :doc:`modernize-replace-random-shuffle <modernize/replace-random-shuffle>`, "Yes"
   :doc:`modernize-return-braced-init-list <modernize/return-braced-init-list>`, "Yes"
   :doc:`modernize-shrink-to-fit <modernize/shrink-to-fit>`, "Yes"
   :doc:`modernize-type-traits <modernize/type-traits>`, "Yes"
   :doc:`modernize-unary-static-assert <modernize/unary-static-assert>`, "Yes"
   :doc:`modernize-use-auto <modernize/use-auto>`, "Yes"
   :doc:`modernize-use-bool-literals <modernize/use-bool-literals>`, "Yes"
   :doc:`modernize-use-constraints <modernize/use-constraints>`, "Yes"
   :doc:`modernize-use-default-member-init <modernize/use-default-member-init>`, "Yes"
   :doc:`modernize-use-designated-initializers <modernize/use-designated-initializers>`, "Yes"
   :doc:`modernize-use-emplace <modernize/use-emplace>`, "Yes"
   :doc:`modernize-use-equals-default <modernize/use-equals-default>`, "Yes"
   :doc:`modernize-use-equals-delete <modernize/use-equals-delete>`, "Yes"
   :doc:`modernize-use-integer-sign-comparison <modernize/use-integer-sign-comparison>`, "Yes"
   :doc:`modernize-use-nodiscard <modernize/use-nodiscard>`, "Yes"
   :doc:`modernize-use-noexcept <modernize/use-noexcept>`, "Yes"
   :doc:`modernize-use-nullptr <modernize/use-nullptr>`, "Yes"
   :doc:`modernize-use-override <modernize/use-override>`, "Yes"
   :doc:`modernize-use-ranges <modernize/use-ranges>`, "Yes"
   :doc:`modernize-use-scoped-lock <modernize/use-scoped-lock>`, "Yes"
   :doc:`modernize-use-starts-ends-with <modernize/use-starts-ends-with>`, "Yes"
   :doc:`modernize-use-std-bit <modernize/use-std-bit>`, "Yes"
   :doc:`modernize-use-std-format <modernize/use-std-format>`, "Yes"
   :doc:`modernize-use-std-numbers <modernize/use-std-numbers>`, "Yes"
   :doc:`modernize-use-std-print <modernize/use-std-print>`, "Yes"
   :doc:`modernize-use-string-view <modernize/use-string-view>`, "Yes"
   :doc:`modernize-use-structured-binding <modernize/use-structured-binding>`, "Yes"
   :doc:`modernize-use-trailing-return-type <modernize/use-trailing-return-type>`, "Yes"
   :doc:`modernize-use-transparent-functors <modernize/use-transparent-functors>`, "Yes"
   :doc:`modernize-use-uncaught-exceptions <modernize/use-uncaught-exceptions>`, "Yes"
   :doc:`modernize-use-using <modernize/use-using>`, "Yes"
   :doc:`mpi-buffer-deref <mpi/buffer-deref>`, "Yes"
   :doc:`mpi-type-mismatch <mpi/type-mismatch>`, "Yes"
   :doc:`objc-assert-equals <objc/assert-equals>`, "Yes"
   :doc:`objc-avoid-nserror-init <objc/avoid-nserror-init>`,
   :doc:`objc-dealloc-in-category <objc/dealloc-in-category>`,
   :doc:`objc-forbidden-subclassing <objc/forbidden-subclassing>`,
   :doc:`objc-missing-hash <objc/missing-hash>`,
   :doc:`objc-nsdate-formatter <objc/nsdate-formatter>`,
   :doc:`objc-nsinvocation-argument-lifetime <objc/nsinvocation-argument-lifetime>`, "Yes"
   :doc:`objc-property-declaration <objc/property-declaration>`, "Yes"
   :doc:`objc-super-self <objc/super-self>`, "Yes"
   :doc:`openmp-exception-escape <openmp/exception-escape>`,
   :doc:`openmp-use-default-none <openmp/use-default-none>`,
   :doc:`performance-avoid-endl <performance/avoid-endl>`, "Yes"
   :doc:`performance-enum-size <performance/enum-size>`,
   :doc:`performance-for-range-copy <performance/for-range-copy>`, "Yes"
   :doc:`performance-implicit-conversion-in-loop <performance/implicit-conversion-in-loop>`,
   :doc:`performance-inefficient-algorithm <performance/inefficient-algorithm>`, "Yes"
   :doc:`performance-inefficient-string-concatenation <performance/inefficient-string-concatenation>`,
   :doc:`performance-inefficient-vector-operation <performance/inefficient-vector-operation>`, "Yes"
   :doc:`performance-move-const-arg <performance/move-const-arg>`, "Yes"
   :doc:`performance-move-constructor-init <performance/move-constructor-init>`,
   :doc:`performance-no-automatic-move <performance/no-automatic-move>`,
   :doc:`performance-no-int-to-ptr <performance/no-int-to-ptr>`,
   :doc:`performance-noexcept-destructor <performance/noexcept-destructor>`, "Yes"
   :doc:`performance-noexcept-move-constructor <performance/noexcept-move-constructor>`, "Yes"
   :doc:`performance-noexcept-swap <performance/noexcept-swap>`, "Yes"
   :doc:`performance-prefer-single-char-overloads <performance/prefer-single-char-overloads>`, "Yes"
   :doc:`performance-string-view-conversions <performance/string-view-conversions>`, "Yes"
   :doc:`performance-trivially-destructible <performance/trivially-destructible>`, "Yes"
   :doc:`performance-type-promotion-in-math-fn <performance/type-promotion-in-math-fn>`, "Yes"
   :doc:`performance-unnecessary-copy-initialization <performance/unnecessary-copy-initialization>`, "Yes"
   :doc:`performance-unnecessary-value-param <performance/unnecessary-value-param>`, "Yes"
   :doc:`performance-use-std-move <performance/use-std-move>`, "Yes"
   :doc:`portability-avoid-pragma-once <portability/avoid-pragma-once>`,
   :doc:`portability-no-assembler <portability/no-assembler>`,
   :doc:`portability-restrict-system-includes <portability/restrict-system-includes>`, "Yes"
   :doc:`portability-simd-intrinsics <portability/simd-intrinsics>`,
   :doc:`portability-std-allocator-const <portability/std-allocator-const>`,
   :doc:`portability-template-virtual-member-function <portability/template-virtual-member-function>`,
   :doc:`readability-ambiguous-smartptr-reset-call <readability/ambiguous-smartptr-reset-call>`, "Yes"
   :doc:`readability-avoid-const-params-in-decls <readability/avoid-const-params-in-decls>`, "Yes"
   :doc:`readability-avoid-nested-conditional-operator <readability/avoid-nested-conditional-operator>`,
   :doc:`readability-avoid-return-with-void-value <readability/avoid-return-with-void-value>`, "Yes"
   :doc:`readability-avoid-unconditional-preprocessor-if <readability/avoid-unconditional-preprocessor-if>`,
   :doc:`readability-braces-around-statements <readability/braces-around-statements>`, "Yes"
   :doc:`readability-const-return-type <readability/const-return-type>`, "Yes"
   :doc:`readability-container-contains <readability/container-contains>`, "Yes"
   :doc:`readability-container-data-pointer <readability/container-data-pointer>`, "Yes"
   :doc:`readability-container-size-empty <readability/container-size-empty>`, "Yes"
   :doc:`readability-convert-member-functions-to-static <readability/convert-member-functions-to-static>`, "Yes"
   :doc:`readability-delete-null-pointer <readability/delete-null-pointer>`, "Yes"
   :doc:`readability-duplicate-include <readability/duplicate-include>`, "Yes"
   :doc:`readability-else-after-return <readability/else-after-return>`, "Yes"
   :doc:`readability-enum-initial-value <readability/enum-initial-value>`, "Yes"
   :doc:`readability-function-cognitive-complexity <readability/function-cognitive-complexity>`,
   :doc:`readability-function-size <readability/function-size>`,
   :doc:`readability-identifier-length <readability/identifier-length>`,
   :doc:`readability-identifier-naming <readability/identifier-naming>`, "Yes"
   :doc:`readability-implicit-bool-conversion <readability/implicit-bool-conversion>`, "Yes"
   :doc:`readability-inconsistent-declaration-parameter-name <readability/inconsistent-declaration-parameter-name>`, "Yes"
   :doc:`readability-inconsistent-ifelse-braces <readability/inconsistent-ifelse-braces>`, "Yes"
   :doc:`readability-isolate-declaration <readability/isolate-declaration>`, "Yes"
   :doc:`readability-magic-numbers <readability/magic-numbers>`,
   :doc:`readability-make-member-function-const <readability/make-member-function-const>`, "Yes"
   :doc:`readability-math-missing-parentheses <readability/math-missing-parentheses>`, "Yes"
   :doc:`readability-misleading-indentation <readability/misleading-indentation>`,
   :doc:`readability-misplaced-array-index <readability/misplaced-array-index>`, "Yes"
   :doc:`readability-named-parameter <readability/named-parameter>`, "Yes"
   :doc:`readability-non-const-parameter <readability/non-const-parameter>`, "Yes"
   :doc:`readability-operators-representation <readability/operators-representation>`, "Yes"
   :doc:`readability-qualified-auto <readability/qualified-auto>`, "Yes"
   :doc:`readability-redundant-access-specifiers <readability/redundant-access-specifiers>`, "Yes"
   :doc:`readability-redundant-casting <readability/redundant-casting>`, "Yes"
   :doc:`readability-redundant-control-flow <readability/redundant-control-flow>`, "Yes"
   :doc:`readability-redundant-declaration <readability/redundant-declaration>`, "Yes"
   :doc:`readability-redundant-function-ptr-dereference <readability/redundant-function-ptr-dereference>`, "Yes"
   :doc:`readability-redundant-inline-specifier <readability/redundant-inline-specifier>`, "Yes"
   :doc:`readability-redundant-lambda-parameter-list <readability/redundant-lambda-parameter-list>`, "Yes"
   :doc:`readability-redundant-member-init <readability/redundant-member-init>`, "Yes"
   :doc:`readability-redundant-nested-if <readability/redundant-nested-if>`, "Yes"
   :doc:`readability-redundant-parentheses <readability/redundant-parentheses>`, "Yes"
   :doc:`readability-redundant-preprocessor <readability/redundant-preprocessor>`,
   :doc:`readability-redundant-qualified-alias <readability/redundant-qualified-alias>`, "Yes"
   :doc:`readability-redundant-smartptr-get <readability/redundant-smartptr-get>`, "Yes"
   :doc:`readability-redundant-string-cstr <readability/redundant-string-cstr>`, "Yes"
   :doc:`readability-redundant-string-init <readability/redundant-string-init>`, "Yes"
   :doc:`readability-redundant-typename <readability/redundant-typename>`, "Yes"
   :doc:`readability-reference-to-constructed-temporary <readability/reference-to-constructed-temporary>`,
   :doc:`readability-simplify-boolean-expr <readability/simplify-boolean-expr>`, "Yes"
   :doc:`readability-simplify-subscript-expr <readability/simplify-subscript-expr>`, "Yes"
   :doc:`readability-static-accessed-through-instance <readability/static-accessed-through-instance>`, "Yes"
   :doc:`readability-static-definition-in-anonymous-namespace <readability/static-definition-in-anonymous-namespace>`, "Yes"
   :doc:`readability-string-compare <readability/string-compare>`, "Yes"
   :doc:`readability-suspicious-call-argument <readability/suspicious-call-argument>`,
   :doc:`readability-trailing-comma <readability/trailing-comma>`, "Yes"
   :doc:`readability-trivial-switch <readability/trivial-switch>`,
   :doc:`readability-uniqueptr-delete-release <readability/uniqueptr-delete-release>`, "Yes"
   :doc:`readability-uppercase-literal-suffix <readability/uppercase-literal-suffix>`, "Yes"
   :doc:`readability-use-anyofallof <readability/use-anyofallof>`,
   :doc:`readability-use-concise-preprocessor-directives <readability/use-concise-preprocessor-directives>`, "Yes"
   :doc:`readability-use-std-min-max <readability/use-std-min-max>`, "Yes"
   :doc:`zircon-temporary-objects <zircon/temporary-objects>`,

Check aliases
-------------

.. csv-table::
   :header: "Name", "Redirect", "Offers fixes"

   :doc:`cert-arr39-c <cert/arr39-c>`, :doc:`bugprone-sizeof-expression <bugprone/sizeof-expression>`,
   :doc:`cert-con36-c <cert/con36-c>`, :doc:`bugprone-spuriously-wake-up-functions <bugprone/spuriously-wake-up-functions>`,
   :doc:`cert-con54-cpp <cert/con54-cpp>`, :doc:`bugprone-spuriously-wake-up-functions <bugprone/spuriously-wake-up-functions>`,
   :doc:`cert-ctr56-cpp <cert/ctr56-cpp>`, :doc:`bugprone-pointer-arithmetic-on-polymorphic-object <bugprone/pointer-arithmetic-on-polymorphic-object>`,
   :doc:`cert-dcl03-c <cert/dcl03-c>`, :doc:`misc-static-assert <misc/static-assert>`, "Yes"
   :doc:`cert-dcl16-c <cert/dcl16-c>`, :doc:`readability-uppercase-literal-suffix <readability/uppercase-literal-suffix>`, "Yes"
   :doc:`cert-dcl37-c <cert/dcl37-c>`, :doc:`bugprone-reserved-identifier <bugprone/reserved-identifier>`, "Yes"
   :doc:`cert-dcl50-cpp <cert/dcl50-cpp>`, :doc:`modernize-avoid-variadic-functions <modernize/avoid-variadic-functions>`,
   :doc:`cert-dcl51-cpp <cert/dcl51-cpp>`, :doc:`bugprone-reserved-identifier <bugprone/reserved-identifier>`, "Yes"
   :doc:`cert-dcl54-cpp <cert/dcl54-cpp>`, :doc:`misc-new-delete-overloads <misc/new-delete-overloads>`,
   :doc:`cert-dcl58-cpp <cert/dcl58-cpp>`, :doc:`bugprone-std-namespace-modification <bugprone/std-namespace-modification>`,
   :doc:`cert-dcl59-cpp <cert/dcl59-cpp>`, :doc:`misc-anonymous-namespace-in-header <misc/anonymous-namespace-in-header>`,
   :doc:`cert-env33-c <cert/env33-c>`, :doc:`bugprone-command-processor <bugprone/command-processor>`,
   :doc:`cert-err09-cpp <cert/err09-cpp>`, :doc:`misc-throw-by-value-catch-by-reference <misc/throw-by-value-catch-by-reference>`,
   :doc:`cert-err33-c <cert/err33-c>`, :doc:`bugprone-unused-return-value <bugprone/unused-return-value>`,
   :doc:`cert-err34-c <cert/err34-c>`, :doc:`bugprone-unchecked-string-to-number-conversion <bugprone/unchecked-string-to-number-conversion>`,
   :doc:`cert-err52-cpp <cert/err52-cpp>`, :doc:`modernize-avoid-setjmp-longjmp <modernize/avoid-setjmp-longjmp>`,
   :doc:`cert-err58-cpp <cert/err58-cpp>`, :doc:`bugprone-throwing-static-initialization <bugprone/throwing-static-initialization>`,
   :doc:`cert-err60-cpp <cert/err60-cpp>`, :doc:`bugprone-exception-copy-constructor-throws <bugprone/exception-copy-constructor-throws>`,
   :doc:`cert-err61-cpp <cert/err61-cpp>`, :doc:`misc-throw-by-value-catch-by-reference <misc/throw-by-value-catch-by-reference>`,
   :doc:`cert-exp42-c <cert/exp42-c>`, :doc:`bugprone-suspicious-memory-comparison <bugprone/suspicious-memory-comparison>`,
   :doc:`cert-exp45-c <cert/exp45-c>`, :doc:`bugprone-assignment-in-selection-statement <bugprone/assignment-in-selection-statement>`,
   :doc:`cert-fio38-c <cert/fio38-c>`, :doc:`misc-non-copyable-objects <misc/non-copyable-objects>`,
   :doc:`cert-flp30-c <cert/flp30-c>`, :doc:`bugprone-float-loop-counter <bugprone/float-loop-counter>`,
   :doc:`cert-flp37-c <cert/flp37-c>`, :doc:`bugprone-suspicious-memory-comparison <bugprone/suspicious-memory-comparison>`,
   :doc:`cert-int09-c <cert/int09-c>`, :doc:`readability-enum-initial-value <readability/enum-initial-value>`, "Yes"
   :doc:`cert-mem57-cpp <cert/mem57-cpp>`, :doc:`bugprone-default-operator-new-on-overaligned-type <bugprone/default-operator-new-on-overaligned-type>`,
   :doc:`cert-msc24-c <cert/msc24-c>`, :doc:`bugprone-unsafe-functions <bugprone/unsafe-functions>`,
   :doc:`cert-msc30-c <cert/msc30-c>`, :doc:`misc-predictable-rand <misc/predictable-rand>`,
   :doc:`cert-msc32-c <cert/msc32-c>`, :doc:`bugprone-random-generator-seed <bugprone/random-generator-seed>`,
   :doc:`cert-msc33-c <cert/msc33-c>`, :doc:`bugprone-unsafe-functions <bugprone/unsafe-functions>`,
   :doc:`cert-msc50-cpp <cert/msc50-cpp>`, :doc:`misc-predictable-rand <misc/predictable-rand>`,
   :doc:`cert-msc51-cpp <cert/msc51-cpp>`, :doc:`bugprone-random-generator-seed <bugprone/random-generator-seed>`,
   :doc:`cert-msc54-cpp <cert/msc54-cpp>`, :doc:`bugprone-signal-handler <bugprone/signal-handler>`,
   :doc:`cert-oop11-cpp <cert/oop11-cpp>`, :doc:`performance-move-constructor-init <performance/move-constructor-init>`,
   :doc:`cert-oop54-cpp <cert/oop54-cpp>`, :doc:`bugprone-unhandled-self-assignment <bugprone/unhandled-self-assignment>`,
   :doc:`cert-oop57-cpp <cert/oop57-cpp>`, :doc:`bugprone-raw-memory-call-on-non-trivial-type <bugprone/raw-memory-call-on-non-trivial-type>`,
   :doc:`cert-oop58-cpp <cert/oop58-cpp>`, :doc:`bugprone-copy-constructor-mutates-argument <bugprone/copy-constructor-mutates-argument>`,
   :doc:`cert-pos44-c <cert/pos44-c>`, :doc:`bugprone-bad-signal-to-kill-thread <bugprone/bad-signal-to-kill-thread>`,
   :doc:`cert-pos47-c <cert/pos47-c>`, :doc:`concurrency-thread-canceltype-asynchronous <concurrency/thread-canceltype-asynchronous>`,
   :doc:`cert-sig30-c <cert/sig30-c>`, :doc:`bugprone-signal-handler <bugprone/signal-handler>`,
   :doc:`cert-str34-c <cert/str34-c>`, :doc:`bugprone-signed-char-misuse <bugprone/signed-char-misuse>`,
   :doc:`tsuki-analyzer-core.BitwiseShift <tsuki-analyzer/core.BitwiseShift>`, `Tsuki Static Analyzer core.BitwiseShift <https://tsuki.llvm.org/docs/analyzer/checkers.html#core-bitwiseshift>`_,
   :doc:`tsuki-analyzer-core.CallAndMessage <tsuki-analyzer/core.CallAndMessage>`, `Tsuki Static Analyzer core.CallAndMessage <https://tsuki.llvm.org/docs/analyzer/checkers.html#core-callandmessage>`_,
   :doc:`tsuki-analyzer-core.DivideZero <tsuki-analyzer/core.DivideZero>`, `Tsuki Static Analyzer core.DivideZero <https://tsuki.llvm.org/docs/analyzer/checkers.html#core-dividezero>`_,
   :doc:`tsuki-analyzer-core.NonNullParamChecker <tsuki-analyzer/core.NonNullParamChecker>`, `Tsuki Static Analyzer core.NonNullParamChecker <https://tsuki.llvm.org/docs/analyzer/checkers.html#core-nonnullparamchecker>`_,
   :doc:`tsuki-analyzer-core.NullDereference <tsuki-analyzer/core.NullDereference>`, `Tsuki Static Analyzer core.NullDereference <https://tsuki.llvm.org/docs/analyzer/checkers.html#core-nulldereference>`_,
   :doc:`tsuki-analyzer-core.StackAddressEscape <tsuki-analyzer/core.StackAddressEscape>`, `Tsuki Static Analyzer core.StackAddressEscape <https://tsuki.llvm.org/docs/analyzer/checkers.html#core-stackaddressescape>`_,
   :doc:`tsuki-analyzer-core.UndefinedBinaryOperatorResult <tsuki-analyzer/core.UndefinedBinaryOperatorResult>`, `Tsuki Static Analyzer core.UndefinedBinaryOperatorResult <https://tsuki.llvm.org/docs/analyzer/checkers.html#core-undefinedbinaryoperatorresult>`_,
   :doc:`tsuki-analyzer-core.VLASize <tsuki-analyzer/core.VLASize>`, `Tsuki Static Analyzer core.VLASize <https://tsuki.llvm.org/docs/analyzer/checkers.html#core-vlasize>`_,
   :doc:`tsuki-analyzer-core.uninitialized.ArraySubscript <tsuki-analyzer/core.uninitialized.ArraySubscript>`, `Tsuki Static Analyzer core.uninitialized.ArraySubscript <https://tsuki.llvm.org/docs/analyzer/checkers.html#core-uninitialized-arraysubscript>`_,
   :doc:`tsuki-analyzer-core.uninitialized.Assign <tsuki-analyzer/core.uninitialized.Assign>`, `Tsuki Static Analyzer core.uninitialized.Assign <https://tsuki.llvm.org/docs/analyzer/checkers.html#core-uninitialized-assign>`_,
   :doc:`tsuki-analyzer-core.uninitialized.Branch <tsuki-analyzer/core.uninitialized.Branch>`, `Tsuki Static Analyzer core.uninitialized.Branch <https://tsuki.llvm.org/docs/analyzer/checkers.html#core-uninitialized-branch>`_,
   :doc:`tsuki-analyzer-core.uninitialized.CapturedBlockVariable <tsuki-analyzer/core.uninitialized.CapturedBlockVariable>`, `Tsuki Static Analyzer core.uninitialized.CapturedBlockVariable <https://tsuki.llvm.org/docs/analyzer/checkers.html#core-uninitialized-capturedblockvariable>`_,
   :doc:`tsuki-analyzer-core.uninitialized.NewArraySize <tsuki-analyzer/core.uninitialized.NewArraySize>`, `Tsuki Static Analyzer core.uninitialized.NewArraySize <https://tsuki.llvm.org/docs/analyzer/checkers.html#core-uninitialized-newarraysize>`_,
   :doc:`tsuki-analyzer-core.uninitialized.UndefReturn <tsuki-analyzer/core.uninitialized.UndefReturn>`, `Tsuki Static Analyzer core.uninitialized.UndefReturn <https://tsuki.llvm.org/docs/analyzer/checkers.html#core-uninitialized-undefreturn>`_,
   :doc:`tsuki-analyzer-cplusplus.ArrayDelete <tsuki-analyzer/cplusplus.ArrayDelete>`, `Tsuki Static Analyzer cplusplus.ArrayDelete <https://tsuki.llvm.org/docs/analyzer/checkers.html#cplusplus-arraydelete>`_,
   :doc:`tsuki-analyzer-cplusplus.InnerPointer <tsuki-analyzer/cplusplus.InnerPointer>`, `Tsuki Static Analyzer cplusplus.InnerPointer <https://tsuki.llvm.org/docs/analyzer/checkers.html#cplusplus-innerpointer>`_,
   :doc:`tsuki-analyzer-cplusplus.Move <tsuki-analyzer/cplusplus.Move>`, `Tsuki Static Analyzer cplusplus.Move <https://tsuki.llvm.org/docs/analyzer/checkers.html#cplusplus-move>`_,
   :doc:`tsuki-analyzer-cplusplus.NewDelete <tsuki-analyzer/cplusplus.NewDelete>`, `Tsuki Static Analyzer cplusplus.NewDelete <https://tsuki.llvm.org/docs/analyzer/checkers.html#cplusplus-newdelete>`_,
   :doc:`tsuki-analyzer-cplusplus.NewDeleteLeaks <tsuki-analyzer/cplusplus.NewDeleteLeaks>`, `Tsuki Static Analyzer cplusplus.NewDeleteLeaks <https://tsuki.llvm.org/docs/analyzer/checkers.html#cplusplus-newdeleteleaks>`_,
   :doc:`tsuki-analyzer-cplusplus.PlacementNew <tsuki-analyzer/cplusplus.PlacementNew>`, `Tsuki Static Analyzer cplusplus.PlacementNew <https://tsuki.llvm.org/docs/analyzer/checkers.html#cplusplus-placementnew>`_,
   :doc:`tsuki-analyzer-cplusplus.SelfAssignment <tsuki-analyzer/cplusplus.SelfAssignment>`, `Tsuki Static Analyzer cplusplus.SelfAssignment <https://tsuki.llvm.org/docs/analyzer/checkers.html#cplusplus-selfassignment>`_,
   :doc:`tsuki-analyzer-cplusplus.StringChecker <tsuki-analyzer/cplusplus.StringChecker>`, `Tsuki Static Analyzer cplusplus.StringChecker <https://tsuki.llvm.org/docs/analyzer/checkers.html#cplusplus-stringchecker>`_,
   :doc:`tsuki-analyzer-deadcode.DeadStores <tsuki-analyzer/deadcode.DeadStores>`, `Tsuki Static Analyzer deadcode.DeadStores <https://tsuki.llvm.org/docs/analyzer/checkers.html#deadcode-deadstores>`_,
   :doc:`tsuki-analyzer-fuchsia.HandleChecker <tsuki-analyzer/fuchsia.HandleChecker>`, `Tsuki Static Analyzer fuchsia.HandleChecker <https://tsuki.llvm.org/docs/analyzer/checkers.html#fuchsia-handlechecker>`_,
   :doc:`tsuki-analyzer-nullability.NullPassedToNonnull <tsuki-analyzer/nullability.NullPassedToNonnull>`, `Tsuki Static Analyzer nullability.NullPassedToNonnull <https://tsuki.llvm.org/docs/analyzer/checkers.html#nullability-nullpassedtononnull>`_,
   :doc:`tsuki-analyzer-nullability.NullReturnedFromNonnull <tsuki-analyzer/nullability.NullReturnedFromNonnull>`, `Tsuki Static Analyzer nullability.NullReturnedFromNonnull <https://tsuki.llvm.org/docs/analyzer/checkers.html#nullability-nullreturnedfromnonnull>`_,
   :doc:`tsuki-analyzer-nullability.NullableDereferenced <tsuki-analyzer/nullability.NullableDereferenced>`, `Tsuki Static Analyzer nullability.NullableDereferenced <https://tsuki.llvm.org/docs/analyzer/checkers.html#nullability-nullabledereferenced>`_,
   :doc:`tsuki-analyzer-nullability.NullablePassedToNonnull <tsuki-analyzer/nullability.NullablePassedToNonnull>`, `Tsuki Static Analyzer nullability.NullablePassedToNonnull <https://tsuki.llvm.org/docs/analyzer/checkers.html#nullability-nullablepassedtononnull>`_,
   :doc:`tsuki-analyzer-nullability.NullableReturnedFromNonnull <tsuki-analyzer/nullability.NullableReturnedFromNonnull>`, `Tsuki Static Analyzer nullability.NullableReturnedFromNonnull <https://tsuki.llvm.org/docs/analyzer/checkers.html#nullability-nullablereturnedfromnonnull>`_,
   :doc:`tsuki-analyzer-optin.core.EnumCastOutOfRange <tsuki-analyzer/optin.core.EnumCastOutOfRange>`, `Tsuki Static Analyzer optin.core.EnumCastOutOfRange <https://tsuki.llvm.org/docs/analyzer/checkers.html#optin-core-enumcastoutofrange>`_,
   :doc:`tsuki-analyzer-optin.cplusplus.UninitializedObject <tsuki-analyzer/optin.cplusplus.UninitializedObject>`, `Tsuki Static Analyzer optin.cplusplus.UninitializedObject <https://tsuki.llvm.org/docs/analyzer/checkers.html#optin-cplusplus-uninitializedobject>`_,
   :doc:`tsuki-analyzer-optin.cplusplus.VirtualCall <tsuki-analyzer/optin.cplusplus.VirtualCall>`, `Tsuki Static Analyzer optin.cplusplus.VirtualCall <https://tsuki.llvm.org/docs/analyzer/checkers.html#optin-cplusplus-virtualcall>`_,
   :doc:`tsuki-analyzer-optin.mpi.MPI-Checker <tsuki-analyzer/optin.mpi.MPI-Checker>`, `Tsuki Static Analyzer optin.mpi.MPI-Checker <https://tsuki.llvm.org/docs/analyzer/checkers.html#optin-mpi-mpi-checker>`_,
   :doc:`tsuki-analyzer-optin.osx.cocoa.localizability.EmptyLocalizationContextChecker <tsuki-analyzer/optin.osx.cocoa.localizability.EmptyLocalizationContextChecker>`, `Tsuki Static Analyzer optin.osx.cocoa.localizability.EmptyLocalizationContextChecker <https://tsuki.llvm.org/docs/analyzer/checkers.html#optin-osx-cocoa-localizability-emptylocalizationcontextchecker>`_,
   :doc:`tsuki-analyzer-optin.osx.cocoa.localizability.NonLocalizedStringChecker <tsuki-analyzer/optin.osx.cocoa.localizability.NonLocalizedStringChecker>`, `Tsuki Static Analyzer optin.osx.cocoa.localizability.NonLocalizedStringChecker <https://tsuki.llvm.org/docs/analyzer/checkers.html#optin-osx-cocoa-localizability-nonlocalizedstringchecker>`_,
   :doc:`tsuki-analyzer-optin.performance.GCDAntipattern <tsuki-analyzer/optin.performance.GCDAntipattern>`, `Tsuki Static Analyzer optin.performance.GCDAntipattern <https://tsuki.llvm.org/docs/analyzer/checkers.html#optin-performance-gcdantipattern>`_,
   :doc:`tsuki-analyzer-optin.performance.Padding <tsuki-analyzer/optin.performance.Padding>`, `Tsuki Static Analyzer optin.performance.Padding <https://tsuki.llvm.org/docs/analyzer/checkers.html#optin-performance-padding>`_,
   :doc:`tsuki-analyzer-optin.portability.UnixAPI <tsuki-analyzer/optin.portability.UnixAPI>`, `Tsuki Static Analyzer optin.portability.UnixAPI <https://tsuki.llvm.org/docs/analyzer/checkers.html#optin-portability-unixapi>`_,
   :doc:`tsuki-analyzer-optin.taint.TaintedAlloc <tsuki-analyzer/optin.taint.TaintedAlloc>`, `Tsuki Static Analyzer optin.taint.TaintedAlloc <https://tsuki.llvm.org/docs/analyzer/checkers.html#optin-taint-taintedalloc>`_,
   :doc:`tsuki-analyzer-osx.API <tsuki-analyzer/osx.API>`, `Tsuki Static Analyzer osx.API <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-api>`_,
   :doc:`tsuki-analyzer-osx.NumberObjectConversion <tsuki-analyzer/osx.NumberObjectConversion>`, `Tsuki Static Analyzer osx.NumberObjectConversion <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-numberobjectconversion>`_,
   :doc:`tsuki-analyzer-osx.ObjCProperty <tsuki-analyzer/osx.ObjCProperty>`, `Tsuki Static Analyzer osx.ObjCProperty <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-objcproperty>`_,
   :doc:`tsuki-analyzer-osx.SecKeychainAPI <tsuki-analyzer/osx.SecKeychainAPI>`, `Tsuki Static Analyzer osx.SecKeychainAPI <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-seckeychainapi>`_,
   :doc:`tsuki-analyzer-osx.cocoa.AtSync <tsuki-analyzer/osx.cocoa.AtSync>`, `Tsuki Static Analyzer osx.cocoa.AtSync <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-atsync>`_,
   :doc:`tsuki-analyzer-osx.cocoa.AutoreleaseWrite <tsuki-analyzer/osx.cocoa.AutoreleaseWrite>`, `Tsuki Static Analyzer osx.cocoa.AutoreleaseWrite <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-autoreleasewrite>`_,
   :doc:`tsuki-analyzer-osx.cocoa.ClassRelease <tsuki-analyzer/osx.cocoa.ClassRelease>`, `Tsuki Static Analyzer osx.cocoa.ClassRelease <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-classrelease>`_,
   :doc:`tsuki-analyzer-osx.cocoa.Dealloc <tsuki-analyzer/osx.cocoa.Dealloc>`, `Tsuki Static Analyzer osx.cocoa.Dealloc <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-dealloc>`_,
   :doc:`tsuki-analyzer-osx.cocoa.IncompatibleMethodTypes <tsuki-analyzer/osx.cocoa.IncompatibleMethodTypes>`, `Tsuki Static Analyzer osx.cocoa.IncompatibleMethodTypes <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-incompatiblemethodtypes>`_,
   :doc:`tsuki-analyzer-osx.cocoa.Loops <tsuki-analyzer/osx.cocoa.Loops>`, `Tsuki Static Analyzer osx.cocoa.Loops <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-loops>`_,
   :doc:`tsuki-analyzer-osx.cocoa.MissingSuperCall <tsuki-analyzer/osx.cocoa.MissingSuperCall>`, `Tsuki Static Analyzer osx.cocoa.MissingSuperCall <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-missingsupercall>`_,
   :doc:`tsuki-analyzer-osx.cocoa.NSAutoreleasePool <tsuki-analyzer/osx.cocoa.NSAutoreleasePool>`, `Tsuki Static Analyzer osx.cocoa.NSAutoreleasePool <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-nsautoreleasepool>`_,
   :doc:`tsuki-analyzer-osx.cocoa.NSError <tsuki-analyzer/osx.cocoa.NSError>`, `Tsuki Static Analyzer osx.cocoa.NSError <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-nserror>`_,
   :doc:`tsuki-analyzer-osx.cocoa.NilArg <tsuki-analyzer/osx.cocoa.NilArg>`, `Tsuki Static Analyzer osx.cocoa.NilArg <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-nilarg>`_,
   :doc:`tsuki-analyzer-osx.cocoa.NonNilReturnValue <tsuki-analyzer/osx.cocoa.NonNilReturnValue>`, `Tsuki Static Analyzer osx.cocoa.NonNilReturnValue <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-nonnilreturnvalue>`_,
   :doc:`tsuki-analyzer-osx.cocoa.ObjCGenerics <tsuki-analyzer/osx.cocoa.ObjCGenerics>`, `Tsuki Static Analyzer osx.cocoa.ObjCGenerics <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-objcgenerics>`_,
   :doc:`tsuki-analyzer-osx.cocoa.RetainCount <tsuki-analyzer/osx.cocoa.RetainCount>`, `Tsuki Static Analyzer osx.cocoa.RetainCount <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-retaincount>`_,
   :doc:`tsuki-analyzer-osx.cocoa.RunLoopAutoreleaseLeak <tsuki-analyzer/osx.cocoa.RunLoopAutoreleaseLeak>`, `Tsuki Static Analyzer osx.cocoa.RunLoopAutoreleaseLeak <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-runloopautoreleaseleak>`_,
   :doc:`tsuki-analyzer-osx.cocoa.SelfInit <tsuki-analyzer/osx.cocoa.SelfInit>`, `Tsuki Static Analyzer osx.cocoa.SelfInit <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-selfinit>`_,
   :doc:`tsuki-analyzer-osx.cocoa.SuperDealloc <tsuki-analyzer/osx.cocoa.SuperDealloc>`, `Tsuki Static Analyzer osx.cocoa.SuperDealloc <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-superdealloc>`_,
   :doc:`tsuki-analyzer-osx.cocoa.UnusedIvars <tsuki-analyzer/osx.cocoa.UnusedIvars>`, `Tsuki Static Analyzer osx.cocoa.UnusedIvars <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-unusedivars>`_,
   :doc:`tsuki-analyzer-osx.cocoa.VariadicMethodTypes <tsuki-analyzer/osx.cocoa.VariadicMethodTypes>`, `Tsuki Static Analyzer osx.cocoa.VariadicMethodTypes <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-cocoa-variadicmethodtypes>`_,
   :doc:`tsuki-analyzer-osx.coreFoundation.CFError <tsuki-analyzer/osx.coreFoundation.CFError>`, `Tsuki Static Analyzer osx.coreFoundation.CFError <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-corefoundation-cferror>`_,
   :doc:`tsuki-analyzer-osx.coreFoundation.CFNumber <tsuki-analyzer/osx.coreFoundation.CFNumber>`, `Tsuki Static Analyzer osx.coreFoundation.CFNumber <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-corefoundation-cfnumber>`_,
   :doc:`tsuki-analyzer-osx.coreFoundation.CFRetainRelease <tsuki-analyzer/osx.coreFoundation.CFRetainRelease>`, `Tsuki Static Analyzer osx.coreFoundation.CFRetainRelease <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-corefoundation-cfretainrelease>`_,
   :doc:`tsuki-analyzer-osx.coreFoundation.containers.OutOfBounds <tsuki-analyzer/osx.coreFoundation.containers.OutOfBounds>`, `Tsuki Static Analyzer osx.coreFoundation.containers.OutOfBounds <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-corefoundation-containers-outofbounds>`_,
   :doc:`tsuki-analyzer-osx.coreFoundation.containers.PointerSizedValues <tsuki-analyzer/osx.coreFoundation.containers.PointerSizedValues>`, `Tsuki Static Analyzer osx.coreFoundation.containers.PointerSizedValues <https://tsuki.llvm.org/docs/analyzer/checkers.html#osx-corefoundation-containers-pointersizedvalues>`_,
   :doc:`tsuki-analyzer-security.FloatLoopCounter <tsuki-analyzer/security.FloatLoopCounter>`, `Tsuki Static Analyzer security.FloatLoopCounter <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-floatloopcounter>`_,
   :doc:`tsuki-analyzer-security.PutenvStackArray <tsuki-analyzer/security.PutenvStackArray>`, `Tsuki Static Analyzer security.PutenvStackArray <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-putenvstackarray-c>`_,
   :doc:`tsuki-analyzer-security.SetgidSetuidOrder <tsuki-analyzer/security.SetgidSetuidOrder>`, `Tsuki Static Analyzer security.SetgidSetuidOrder <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-setgidsetuidorder-c>`_,
   :doc:`tsuki-analyzer-security.cert.env.InvalidPtr <tsuki-analyzer/security.cert.env.InvalidPtr>`, `Tsuki Static Analyzer security.cert.env.InvalidPtr <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-cert-env-invalidptr>`_,
   :doc:`tsuki-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling <tsuki-analyzer/security.insecureAPI.DeprecatedOrUnsafeBufferHandling>`, `Tsuki Static Analyzer security.insecureAPI.DeprecatedOrUnsafeBufferHandling <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-insecureapi-deprecatedorunsafebufferhandling>`_,
   :doc:`tsuki-analyzer-security.insecureAPI.UncheckedReturn <tsuki-analyzer/security.insecureAPI.UncheckedReturn>`, `Tsuki Static Analyzer security.insecureAPI.UncheckedReturn <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-insecureapi-uncheckedreturn>`_,
   :doc:`tsuki-analyzer-security.insecureAPI.bcmp <tsuki-analyzer/security.insecureAPI.bcmp>`, `Tsuki Static Analyzer security.insecureAPI.bcmp <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-insecureapi-bcmp>`_,
   :doc:`tsuki-analyzer-security.insecureAPI.bcopy <tsuki-analyzer/security.insecureAPI.bcopy>`, `Tsuki Static Analyzer security.insecureAPI.bcopy <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-insecureapi-bcopy>`_,
   :doc:`tsuki-analyzer-security.insecureAPI.bzero <tsuki-analyzer/security.insecureAPI.bzero>`, `Tsuki Static Analyzer security.insecureAPI.bzero <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-insecureapi-bzero>`_,
   :doc:`tsuki-analyzer-security.insecureAPI.decodeValueOfObjCType <tsuki-analyzer/security.insecureAPI.decodeValueOfObjCType>`, `Tsuki Static Analyzer security.insecureAPI.decodeValueOfObjCType <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-insecureapi-decodevalueofobjctype>`_,
   :doc:`tsuki-analyzer-security.insecureAPI.getpw <tsuki-analyzer/security.insecureAPI.getpw>`, `Tsuki Static Analyzer security.insecureAPI.getpw <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-insecureapi-getpw>`_,
   :doc:`tsuki-analyzer-security.insecureAPI.gets <tsuki-analyzer/security.insecureAPI.gets>`, `Tsuki Static Analyzer security.insecureAPI.gets <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-insecureapi-gets>`_,
   :doc:`tsuki-analyzer-security.insecureAPI.mkstemp <tsuki-analyzer/security.insecureAPI.mkstemp>`, `Tsuki Static Analyzer security.insecureAPI.mkstemp <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-insecureapi-mkstemp>`_,
   :doc:`tsuki-analyzer-security.insecureAPI.mktemp <tsuki-analyzer/security.insecureAPI.mktemp>`, `Tsuki Static Analyzer security.insecureAPI.mktemp <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-insecureapi-mktemp>`_,
   :doc:`tsuki-analyzer-security.insecureAPI.rand <tsuki-analyzer/security.insecureAPI.rand>`, `Tsuki Static Analyzer security.insecureAPI.rand <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-insecureapi-rand>`_,
   :doc:`tsuki-analyzer-security.insecureAPI.strcpy <tsuki-analyzer/security.insecureAPI.strcpy>`, `Tsuki Static Analyzer security.insecureAPI.strcpy <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-insecureapi-strcpy>`_,
   :doc:`tsuki-analyzer-security.insecureAPI.vfork <tsuki-analyzer/security.insecureAPI.vfork>`, `Tsuki Static Analyzer security.insecureAPI.vfork <https://tsuki.llvm.org/docs/analyzer/checkers.html#security-insecureapi-vfork>`_,
   :doc:`tsuki-analyzer-unix.API <tsuki-analyzer/unix.API>`, `Tsuki Static Analyzer unix.API <https://tsuki.llvm.org/docs/analyzer/checkers.html#unix-api>`_,
   :doc:`tsuki-analyzer-unix.BlockInCriticalSection <tsuki-analyzer/unix.BlockInCriticalSection>`, `Tsuki Static Analyzer unix.BlockInCriticalSection <https://tsuki.llvm.org/docs/analyzer/checkers.html#unix-blockincriticalsection>`_,
   :doc:`tsuki-analyzer-unix.Errno <tsuki-analyzer/unix.Errno>`, `Tsuki Static Analyzer unix.Errno <https://tsuki.llvm.org/docs/analyzer/checkers.html#unix-errno>`_,
   :doc:`tsuki-analyzer-unix.Malloc <tsuki-analyzer/unix.Malloc>`, `Tsuki Static Analyzer unix.Malloc <https://tsuki.llvm.org/docs/analyzer/checkers.html#unix-malloc>`_,
   :doc:`tsuki-analyzer-unix.MallocSizeof <tsuki-analyzer/unix.MallocSizeof>`, `Tsuki Static Analyzer unix.MallocSizeof <https://tsuki.llvm.org/docs/analyzer/checkers.html#unix-mallocsizeof>`_,
   :doc:`tsuki-analyzer-unix.MismatchedDeallocator <tsuki-analyzer/unix.MismatchedDeallocator>`, `Tsuki Static Analyzer unix.MismatchedDeallocator <https://tsuki.llvm.org/docs/analyzer/checkers.html#unix-mismatcheddeallocator>`_,
   :doc:`tsuki-analyzer-unix.StdCLibraryFunctions <tsuki-analyzer/unix.StdCLibraryFunctions>`, `Tsuki Static Analyzer unix.StdCLibraryFunctions <https://tsuki.llvm.org/docs/analyzer/checkers.html#unix-stdclibraryfunctions>`_,
   :doc:`tsuki-analyzer-unix.Stream <tsuki-analyzer/unix.Stream>`, `Tsuki Static Analyzer unix.Stream <https://tsuki.llvm.org/docs/analyzer/checkers.html#unix-stream>`_,
   :doc:`tsuki-analyzer-unix.Vfork <tsuki-analyzer/unix.Vfork>`, `Tsuki Static Analyzer unix.Vfork <https://tsuki.llvm.org/docs/analyzer/checkers.html#unix-vfork>`_,
   :doc:`tsuki-analyzer-unix.cstring.BadSizeArg <tsuki-analyzer/unix.cstring.BadSizeArg>`, `Tsuki Static Analyzer unix.cstring.BadSizeArg <https://tsuki.llvm.org/docs/analyzer/checkers.html#unix-cstring-badsizearg>`_,
   :doc:`tsuki-analyzer-unix.cstring.NullArg <tsuki-analyzer/unix.cstring.NullArg>`, `Tsuki Static Analyzer unix.cstring.NullArg <https://tsuki.llvm.org/docs/analyzer/checkers.html#unix-cstring-nullarg>`_,
   :doc:`tsuki-analyzer-webkit.NoUncountedMemberChecker <tsuki-analyzer/webkit.NoUncountedMemberChecker>`, `Tsuki Static Analyzer webkit.NoUncountedMemberChecker <https://tsuki.llvm.org/docs/analyzer/checkers.html#webkit-nouncountedmemberchecker>`_,
   :doc:`tsuki-analyzer-webkit.RefCntblBaseVirtualDtor <tsuki-analyzer/webkit.RefCntblBaseVirtualDtor>`, `Tsuki Static Analyzer webkit.RefCntblBaseVirtualDtor <https://tsuki.llvm.org/docs/analyzer/checkers.html#webkit-refcntblbasevirtualdtor>`_,
   :doc:`tsuki-analyzer-webkit.UncountedLambdaCapturesChecker <tsuki-analyzer/webkit.UncountedLambdaCapturesChecker>`, `Tsuki Static Analyzer webkit.UncountedLambdaCapturesChecker <https://tsuki.llvm.org/docs/analyzer/checkers.html#webkit-uncountedlambdacaptureschecker>`_,
   :doc:`cppcoreguidelines-avoid-c-arrays <cppcoreguidelines/avoid-c-arrays>`, :doc:`modernize-avoid-c-arrays <modernize/avoid-c-arrays>`,
   :doc:`cppcoreguidelines-avoid-magic-numbers <cppcoreguidelines/avoid-magic-numbers>`, :doc:`readability-magic-numbers <readability/magic-numbers>`,
   :doc:`cppcoreguidelines-c-copy-assignment-signature <cppcoreguidelines/c-copy-assignment-signature>`, :doc:`misc-unconventional-assign-operator <misc/unconventional-assign-operator>`,
   :doc:`cppcoreguidelines-explicit-constructor <cppcoreguidelines/explicit-constructor>`, :doc:`misc-explicit-constructor <misc/explicit-constructor>`, "Yes"
   :doc:`cppcoreguidelines-explicit-virtual-functions <cppcoreguidelines/explicit-virtual-functions>`, :doc:`modernize-use-override <modernize/use-override>`, "Yes"
   :doc:`cppcoreguidelines-macro-to-enum <cppcoreguidelines/macro-to-enum>`, :doc:`modernize-macro-to-enum <modernize/macro-to-enum>`, "Yes"
   :doc:`cppcoreguidelines-narrowing-conversions <cppcoreguidelines/narrowing-conversions>`, :doc:`bugprone-narrowing-conversions <bugprone/narrowing-conversions>`,
   :doc:`cppcoreguidelines-noexcept-destructor <cppcoreguidelines/noexcept-destructor>`, :doc:`performance-noexcept-destructor <performance/noexcept-destructor>`, "Yes"
   :doc:`cppcoreguidelines-noexcept-move-operations <cppcoreguidelines/noexcept-move-operations>`, :doc:`performance-noexcept-move-constructor <performance/noexcept-move-constructor>`, "Yes"
   :doc:`cppcoreguidelines-noexcept-swap <cppcoreguidelines/noexcept-swap>`, :doc:`performance-noexcept-swap <performance/noexcept-swap>`, "Yes"
   :doc:`cppcoreguidelines-non-private-member-variables-in-classes <cppcoreguidelines/non-private-member-variables-in-classes>`, :doc:`misc-non-private-member-variables-in-classes <misc/non-private-member-variables-in-classes>`,
   :doc:`cppcoreguidelines-use-default-member-init <cppcoreguidelines/use-default-member-init>`, :doc:`modernize-use-default-member-init <modernize/use-default-member-init>`, "Yes"
   :doc:`fuchsia-header-anon-namespaces <fuchsia/header-anon-namespaces>`, :doc:`misc-anonymous-namespace-in-header <misc/anonymous-namespace-in-header>`,
   :doc:`fuchsia-multiple-inheritance <fuchsia/multiple-inheritance>`, :doc:`misc-multiple-inheritance <misc/multiple-inheritance>`,
   :doc:`google-build-namespaces <google/build-namespaces>`, :doc:`misc-anonymous-namespace-in-header <misc/anonymous-namespace-in-header>`,
   :doc:`google-explicit-constructor <google/explicit-constructor>`, :doc:`misc-explicit-constructor <misc/explicit-constructor>`, "Yes"
   :doc:`google-readability-braces-around-statements <google/readability-braces-around-statements>`, :doc:`readability-braces-around-statements <readability/braces-around-statements>`, "Yes"
   :doc:`google-readability-casting <google/readability-casting>`, :doc:`modernize-avoid-c-style-cast <modernize/avoid-c-style-cast>`, "Yes"
   :doc:`google-readability-function-size <google/readability-function-size>`, :doc:`readability-function-size <readability/function-size>`,
   :doc:`google-readability-namespace-comments <google/readability-namespace-comments>`, :doc:`llvm-namespace-comment <llvm/namespace-comment>`,
   :doc:`llvm-else-after-return <llvm/else-after-return>`, :doc:`readability-else-after-return <readability/else-after-return>`, "Yes"
   :doc:`llvm-qualified-auto <llvm/qualified-auto>`, :doc:`readability-qualified-auto <readability/qualified-auto>`, "Yes"
   :doc:`performance-faster-string-find <performance/faster-string-find>`, :doc:`performance-prefer-single-char-overloads <performance/prefer-single-char-overloads>`, "Yes"
