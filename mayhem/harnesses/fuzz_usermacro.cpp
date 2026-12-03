// User macro file (.txsmacro, JSON): Macro::loadFromText, then the tag and trigger handling the
// app applies to an imported macro (as src/tests/usermacro_t.cpp).
#include "fuzz_common.h"
#include "usermacro.h"
#include <QJsonDocument>
#include <QJsonParseError>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	txsFuzzApp();
	QString text = QString::fromUtf8(reinterpret_cast<const char *>(data), int(size));
	// Precondition from Macro::loadFromText itself (src/usermacro.cpp): text that is not valid JSON
	// is reported with a modal QMessageBox::exec(), which waits for a user click forever when
	// headless. Same QJsonDocument::fromJson(text.toUtf8()) check it does first; reject with -1.
	QJsonParseError err;
	QJsonDocument::fromJson(text.toUtf8(), &err);
	if (err.error != QJsonParseError::NoError) return -1;
	Macro m;
	if (!m.loadFromText(text))
		return 0;
	(void)m.getTag();
	m.setTrigger(m.trigger);
	return 0;
}
