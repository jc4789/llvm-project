// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

include "llvm/Option/OptParser.td"

multiclass EEq<string name, string metavar, string help> {
  def NAME : Separate<["--"], name>, MetaVarName<metavar>;
  def NAME # _eq : Joined<["--"], name # "=">,
                   Alias<!cast<Separate>(NAME)>,
                   MetaVarName<metavar>,
                   HelpText<help>;
}

defm out : EEq<"out", "<path>", "Path to output file">;

defm kind : EEq<"kind", "<kind>",
  "Output kind (program, library, driver, kernel, object, uefi)">;

defm name : EEq<"name", "<name>", "Image name stored in the output header">;

defm entry : EEq<"entry", "<symbol>", "Entry point symbol name">;

defm init : EEq<"init", "<symbol>", "Initialization function symbol name">;

defm fini : EEq<"fini", "<symbol>", "Finalization function symbol name">;

def version : Flag<["--"], "version">,
  HelpText<"Display version information and exit">;

def help : Flag<["--"], "help">,
  HelpText<"Display available options and exit">;
