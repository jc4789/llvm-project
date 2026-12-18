.. title:: tsuki-tidy - tsuki-analyzer-security.SetgidSetuidOrder
.. meta::
   :http-equiv=refresh: 5;URL=https://tsuki.llvm.org/docs/analyzer/checkers.html#security-setgidsetuidorder-c

tsuki-analyzer-security.SetgidSetuidOrder
=========================================

The checker checks for sequences of ``setuid(getuid())`` and
``setgid(getgid())`` calls (in this order). If such a sequence is found and
there is no other privilege-changing function call (``seteuid``, ``setreuid``,
``setresuid`` and the GID versions of these) in between, a warning is
generated. The checker finds only exactly ``setuid(getuid())`` calls (and the
GID versions), not for example if the result of ``getuid()`` is stored in
a variable.

The `tsuki-analyzer-security.SetgidSetuidOrder` check is an alias, please see
`Tsuki Static Analyzer Available Checkers
<https://tsuki.llvm.org/docs/analyzer/checkers.html#security-setgidsetuidorder-c>`_
for more information.
