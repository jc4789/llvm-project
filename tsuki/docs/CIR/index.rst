=======
TsukiIR
=======

.. warning::
    The project of upstreaming TsukiIR support from the incubator repository is
    still in progress, and TsukiIR is not included in a default tsuki build. The
    documentation may be incomplete and out-of-date.

TsukiIR is a high-level representation in Tsuki that reflects aspects of the
C/C++ languages and their extensions. It is implemented using MLIR and occupies
a position between Tsuki's AST and LLVM IR.

TsukiIR Design Documents
========================

.. toctree::
    :numbered:
    :maxdepth: 1

    ABILowering
    CleanupAndEHDesign
    CodeDuplication
