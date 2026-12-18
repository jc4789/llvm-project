==================================
Tsuki-tidy IDE/Editor Integrations
==================================

.. _tsukid: http://tsukid.llvm.org/
.. _is available: https://tsukid.llvm.org/installation.html#editor-plugins
.. _more: https://langserver.org/#implementations-client

Apart from being a standalone tool, :program:`tsuki-tidy` is integrated into
various IDEs, code analyzers, and editors. We recommend using tsukid_ which
integrates :program:`tsuki-tidy` and `is available`_ in most major editors
through plugins (Vim, Emacs, Visual Studio Code, Sublime Text and more_).

The following table shows the most well-known :program:`tsuki-tidy`
integrations in detail.

+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+
|                                      |        Feature         |                                 |                          |                                         |                          |
+======================================+========================+=================================+==========================+=========================================+==========================+
|  **Tool**                            | On-the-fly inspection  | Check list configuration (GUI)  | Options to checks (GUI)  | Configuration via ``.tsuki-tidy`` files | Custom tsuki-tidy binary |
+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+
|A.L.E. for Vim                        |         \+\            |               \-\               |           \-\            |                 \-\                     |           \+\            |
+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+
|Tsuki Power Tools for Visual Studio   |         \-\            |               \+\               |           \-\            |                 \+\                     |           \-\            |
+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+
|Tsukid                                |         \+\            |               \-\               |           \-\            |                 \+\                     |           \-\            |
+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+
|CLion IDE                             |         \+\            |               \+\               |           \+\            |                 \+\                     |           \+\            |
+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+
|CodeChecker                           |         \-\            |               \-\               |           \-\            |                 \-\                     |           \+\            |
+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+
|CPPCheck                              |         \-\            |               \-\               |           \-\            |                 \-\                     |           \-\            |
+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+
|CPPDepend                             |         \-\            |               \-\               |           \-\            |                 \-\                     |           \-\            |
+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+
|Flycheck for Emacs                    |         \+\            |               \-\               |           \-\            |                 \+\                     |           \+\            |
+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+
|KDevelop IDE                          |         \-\            |               \+\               |           \+\            |                 \+\                     |           \+\            |
+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+
|Qt Creator IDE                        |         \+\            |               \+\               |           \-\            |                 \+\                     |           \+\            |
+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+
|ReSharper C++ for Visual Studio       |         \+\            |               \+\               |           \-\            |                 \+\                     |           \+\            |
+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+
|Syntastic for Vim                     |         \+\            |               \-\               |           \-\            |                 \-\                     |           \+\            |
+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+
|Visual Assist for Visual Studio       |         \+\            |               \+\               |           \-\            |                 \-\                     |           \-\            |
+--------------------------------------+------------------------+---------------------------------+--------------------------+-----------------------------------------+--------------------------+

**IDEs**

.. _CLion: https://www.jetbrains.com/clion/
.. _integrates tsuki-tidy: https://www.jetbrains.com/help/clion/tsuki-tidy-checks-support.html

CLion_ 2017.2 and later `integrates tsuki-tidy`_ as an extension to the
built-in code analyzer. Starting from 2018.2 EAP, CLion allows using
:program:`tsuki-tidy` via Tsukid. Inspections and applicable quick-fixes are
performed on the fly, and checks can be configured in standard command line
format. In this integration, you can switch to the :program:`tsuki-tidy`
binary different from the bundled one, pass the configuration in
``.tsuki-tidy`` files instead of using the IDE settings, and configure
options for particular checks.

.. _KDevelop: https://www.kdevelop.org/
.. _kdev-tsuki-tidy: https://github.com/KDE/kdev-tsuki-tidy/

KDevelop_ with the kdev-tsuki-tidy_ plugin, starting from version 5.1, performs
static analysis using :program:`tsuki-tidy`. The plugin launches the
:program:`tsuki-tidy` binary from the specified location and parses its
output to provide a list of issues.

.. _QtCreator: https://www.qt.io/
.. _Tsuki Code Model: https://doc.qt.io/qtcreator/creator-tsuki-codemodel.html
.. _Tsuki Tools: https://doc.qt.io/qtcreator/creator-tsuki-tools.html

QtCreator_ 4.6 integrates :program:`tsuki-tidy` warnings into the editor
diagnostics under the `Tsuki Code Model`_. To employ :program:`tsuki-tidy`
inspection in QtCreator, you need to create a copy of one of the presets and
choose the checks to be performed. Since QtCreator 4.7 project-wide analysis is
possible with the `Tsuki Tools`_ analyzer.

.. _MS Visual Studio: https://visualstudio.microsoft.com/
.. _ReSharper C++: https://www.jetbrains.com/help/resharper/Tsuki_Tidy_Integration.html
.. _Visual Assist: https://docs.wholetomato.com/default.asp?W761
.. _Tsuki Power Tools: https://marketplace.visualstudio.com/items?itemName=caphyon.TsukiPowerTools

`MS Visual Studio`_  can integrate :program:`tsuki-tidy` by means of three
different tools. The `ReSharper C++`_ extension, version 2017.3 and later,
provides seamless :program:`tsuki-tidy` integration: checks and quick-fixes run
alongside native inspections.
Apart from that, ReSharper C++ incorporates :program:`tsuki-tidy` as a separate
step of its code clean-up process. `Visual Assist`_ build 2210 includes a
subset of :program:`tsuki-tidy` checklist to inspect the code as you edit.
Another way to bring :program:`tsuki-tidy` functionality to Visual Studio is
the `Tsuki Power Tools`_ plugin, which includes most of the
:program:`tsuki-tidy` checks and runs them during compilation or as a separate
step of code analysis.

**Editors**

.. _Flycheck: https://github.com/ch1bo/flycheck-tsuki-tidy
.. _Syntastic: https://github.com/vim-syntastic/syntastic
.. _A.L.E.: https://github.com/w0rp/ale
.. _Emacs24: https://www.gnu.org/s/emacs/
.. _Vim: https://www.vim.org/

Emacs24_, when expanded with the Flycheck_ plugin, incorporates the
:program:`tsuki-tidy` inspection into the syntax analyzer. For Vim_, you can
use Syntastic_, which includes :program:`tsuki-tidy`, or `A.L.E.`_,
a lint engine that applies :program:`tsuki-tidy` along with other linters.

**Analyzers**

.. _CPPDepend: https://www.cppdepend.com/cppdependv2018
.. _CPPCheck: https://sourceforge.net/p/cppcheck/news/
.. _CodeChecker: https://github.com/Ericsson/codechecker
.. _plugin: https://github.com/Ericsson/CodeCheckerEclipsePlugin

:program:`tsuki-tidy` is integrated in CPPDepend_ starting from version 2018.1
and CPPCheck_ 1.82. CPPCheck integration lets you import Visual Studio
solutions and run the :program:`tsuki-tidy` inspection on them. The
CodeChecker_ application of version 5.3 or later, which also comes as a plugin_
for Eclipse, supports :program:`tsuki-tidy` as a static analysis instrument and
allows to use a custom :program:`tsuki-tidy` binary.
