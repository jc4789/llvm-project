// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

include "llvm/Option/OptParser.td"

def out : Joined<["--"], "out=">,
  MetaVarName<"<path>">,
  HelpText<"Path to output file">;

def kind : Joined<["--"], "kind=">,
  MetaVarName<"<kind>">,
  HelpText<"Output kind (program, library, driver, kernel, object, uefi)">;

def name : Joined<["--"], "name=">,
  MetaVarName<"<name>">,
  HelpText<"Image name stored in the output header">;

def entry : Joined<["--"], "entry=">,
  MetaVarName<"<symbol>">,
  HelpText<"Entry point symbol name">;

def attach : Joined<["--"], "attach=">,
  MetaVarName<"<name>=<path>">,
  HelpText<"Attach a named file into NOS_TABLE_ATTACHED (may be repeated)">;

def version : Flag<["--"], "version">,
  HelpText<"Display version information and exit">;

def help : Flag<["--"], "help">,
  HelpText<"Display available options and exit">;
