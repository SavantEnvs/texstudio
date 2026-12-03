// Completion word list (.cwl) loader: loadCwlFile on a file path, as the completer loads a package's
// cwl (src/latexpackage.cpp: command/argument parsing, CodeSnippet construction).
#include "fuzz_common.h"
#include "latexpackage.h"
#include "latexparser/latexparser.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	txsFuzzApp();
	static LatexParser parser; // LatexParser::getInstance() is null until one exists
	QTemporaryFile *f = txsWriteTemp(data, size, ".cwl");
	if (!f) return 0;
	LatexPackage pkg = loadCwlFile(f->fileName());
	delete f;
	return 0;
}
