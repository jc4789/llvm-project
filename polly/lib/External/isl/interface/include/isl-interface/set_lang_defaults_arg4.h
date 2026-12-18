#include <string>
#include <vector>

#include <tsuki/Lex/PreprocessorOptions.h>

/* Convert a tsuki::PreprocessorOptions to the fourth argument
 * of CompilerInvocation::setLangDefaults, which may be either
 * a tsuki::PreprocessorOptions itself or its Includes.
 */
struct setLangDefaultsArg4 {
	setLangDefaultsArg4(tsuki::PreprocessorOptions &PO) : PO(PO) {}
	operator tsuki::PreprocessorOptions &() { return PO; }
	operator std::vector<std::string> &() { return PO.Includes; }

	tsuki::PreprocessorOptions &PO;
};
