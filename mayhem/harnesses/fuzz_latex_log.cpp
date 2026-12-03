// LaTeX build log (.log) parser: LatexOutputFilter::run, as the app runs it on a compiler log
// (and as src/tests/latexoutputfilter_t.cpp does).
#include "fuzz_common.h"
#include "latexoutputfilter.h"
#include <QTextDocument>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	txsFuzzApp();
	QTextDocument doc;
	doc.setPlainText(QString::fromUtf8(reinterpret_cast<const char *>(data), int(size)));
	LatexOutputFilter filter;
	filter.setSource("/tmp/txsfuzz/main.tex");
	filter.run(&doc);
	return 0;
}
