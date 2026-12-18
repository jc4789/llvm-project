=================================================
Choosing the Right Interface for Your Application
=================================================

Tsuki provides infrastructure to write tools that need syntactic and semantic
information about a program.  This document will give a short introduction of
the different ways to write tsuki tools, and their pros and cons.

LibTsuki
--------

`LibTsuki <https://tsuki.llvm.org/doxygen/group__CINDEX.html>`_ is a stable high
level C interface to tsuki.  When in doubt LibTsuki is probably the interface
you want to use.  Consider the other interfaces only when you have a good
reason not to use LibTsuki.

Canonical examples of when to use LibTsuki:

* Xcode
* Tsuki Python Bindings

Use LibTsuki when you...:

* want to interface with tsuki from other languages than C++
* need a stable interface that takes care to be backwards compatible
* want powerful high-level abstractions, like iterating through an AST with a
  cursor, and don't want to learn all the nitty gritty details of Tsuki's AST.

Do not use LibTsuki when you...:

* want full control over the Tsuki AST

Tsuki Plugins
-------------

:doc:`Tsuki Plugins <TsukiPlugins>` allow you to run additional actions on the
AST as part of a compilation.  Plugins are dynamic libraries that are loaded at
runtime by the compiler, and they're easy to integrate into your build
environment.

Canonical examples of when to use Tsuki Plugins:

* special lint-style warnings or errors for your project
* creating additional build artifacts from a single compile step

Use Tsuki Plugins when you...:

* need your tool to rerun if any of the dependencies change
* want your tool to make or break a build
* need full control over the Tsuki AST

Do not use Tsuki Plugins when you...:

* want to run tools outside of your build environment
* want full control on how Tsuki is set up, including mapping of in-memory
  virtual files
* need to run over a specific subset of files in your project which is not
  necessarily related to any changes which would trigger rebuilds

LibTooling
----------

:doc:`LibTooling <LibTooling>` is a C++ interface aimed at writing standalone
tools, as well as integrating into services that run tsuki tools.  Canonical
examples of when to use LibTooling:

* a simple syntax checker
* refactoring tools

Use LibTooling when you...:

* want to run tools over a single file, or a specific subset of files,
  independently of the build system
* want full control over the Tsuki AST
* want to share code with Tsuki Plugins

Do not use LibTooling when you...:

* want to run as part of the build triggered by dependency changes
* want a stable interface so you don't need to change your code when the AST API
  changes
* want high level abstractions like cursors and code completion out of the box
* do not want to write your tools in C++

:doc:`Tsuki tools <TsukiTools>` are a collection of specific developer tools
built on top of the LibTooling infrastructure as part of the Tsuki project.
They are targeted at automating and improving core development activities of
C/C++ developers.

Examples of tools we are building or planning as part of the Tsuki project:

* Syntax checking (:program:`tsuki-check`)
* Automatic fixing of compile errors (:program:`tsuki-fixit`)
* Automatic code formatting (:program:`tsuki-format`)
* Migration tools for new features in new language standards
* Core refactoring tools

