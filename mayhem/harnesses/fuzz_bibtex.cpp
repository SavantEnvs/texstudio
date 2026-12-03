// BibTeX database (.bib) scanner: BibTeXFileInfo::loadIfModified -> load -> parse, the path the
// app takes for every \bibliography file a document mentions.
#include "fuzz_common.h"
#include "bibtexparser.h"
#include <QFileInfo>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	txsFuzzApp();
	QTemporaryFile *f = txsWriteTemp(data, size, ".bib");
	if (!f) return 0;
	BibTeXFileInfo info;
	info.codec = nullptr;
	info.loadIfModified(QFileInfo(f->fileName()));
	delete f;
	return 0;
}
