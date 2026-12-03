// Encoding detection on file open: Encoding::guessEncoding (BOM / UTF-16 heuristics, inputenc and
// TeXShop magic-comment scan), as QDocument::load calls it on the raw file bytes.
#include "fuzz_common.h"
#include "encoding.h"
#include <QTextCodec>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	txsFuzzApp();
	QByteArray d(reinterpret_cast<const char *>(data), int(size));
	QTextCodec *guess = nullptr;
	int sure = 0;
	Encoding::guessEncoding(d, guess, sure);
	return 0;
}
