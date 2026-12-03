// .tex document + table operations: the input is loaded into a LatexEditorView the way the app
// opens a file (src/texstudio.cpp, Texstudio::load: LatexDocument + LatexEditorView with
// configManager.editorConfig, the app-wide LatexCompleter set), so the lexer, patchStructure
// (\usepackage -> cwl loading via gatherCompletionFiles, labels, sections, user commands) and the
// SyntaxCheck thread run over it. SyntaxCheck::waitForQueueProcess() is upstream's own helper for
// this (src/syntaxcheck.cpp; used by src/tests/tablemanipulation_t.cpp); mayhem/build.sh compiles
// syntaxcheck.cpp and this file without NO_TESTS so it exists (the define only hides that one
// non-virtual method, src/syntaxcheck.h). Then, for each tabular-type environment found, the
// LatexTables operations the table menu runs are applied: addColumn, removeColumn, addRow,
// alignTableCols (src/tablemanipulation.cpp); the first three only on closed environments, as the
// app checks doc->isEnvClosed(env) before each of them (src/texstudio.cpp, addRowCB and others).
#include "fuzz_common.h"
#include "buildmanager.h"
#include "latexcompleter.h"
#include "latexcompleter_config.h"
#include "latexdocument.h"
#include "latexeditorview.h"
#include "latexparser/latexparser.h"
#include "qdocumentcursor.h"
#include "qeditor.h"
#include "qformatfactory.h"
#include "qlanguagefactory.h"
#include <QFileInfo>
#include <set>
#include "tablemanipulation.h"
#include "utilsSystem.h"
#include <unistd.h>

// LatexDocument::synChecker is private; LatexDocument names its table test (src/tests/
// tablemanipulation_t.cpp, not built here) a friend to reach it, so this class takes that name.
class TableManipulationTest
{
public:
	static void wait(LatexDocument *doc) { doc->synChecker.waitForQueueProcess(); }
};

namespace {
void waitSyntaxCheck(LatexDocument *doc) { TableManipulationTest::wait(doc); }

ConfigManager *cfg = nullptr;
QFormatFactory *formats = nullptr;
QLanguageFactory *languages = nullptr;
// LatexPackage::loadCwlFile adds table environments a package's cwl declares to these
// process-global sets (src/latexpackage.cpp); restored to the built-in lists before every input.
QSet<QString> tabNames0, tblrNames0, tabOneOpt0, mathTables0;

void setup()
{
	if (cfg) return;
	txsFuzzApp();
	// the app-wide LatexParser (LatexParser::getInstance() is null until one exists), with the
	// package aliases the app imports at start (Texstudio::Texstudio)
	static LatexParser parser;
	qRegisterMetaType<LatexParser>();
	parser.importCwlAliases(findResourceFile("completion/cwlAliases.dat"));
	txsFuzzConfig();
	cfg = dynamic_cast<ConfigManager *>(ConfigManagerInterface::getInstance());
	if (!cfg) abort();
	// The editor and completer configs are only filled by ConfigManager::readSettings (it applies
	// every registered option's default). Run it once, as the app does at start, against an empty
	// settings file in a private scratch dir (portable mode via configDirOverride), with the
	// BuildManager it reads its build commands into.
	QByteArray tmpl = (QDir::tempPath() + "/txsfuzz-tex-XXXXXX").toLocal8Bit();
	if (!mkdtemp(tmpl.data())) abort();
	ConfigManager::configDirOverride = QString::fromLocal8Bit(tmpl) + "/";
	cfg->buildManager = new BuildManager();
	cfg->buildManager->registerOptions(*cfg); // as Texstudio::readSettings does before reading
	cfg->readSettings();
	// the format scheme and the LaTeX language definition the app gives every editor
	// (Texstudio::Texstudio, Texstudio::load -> QLanguageFactory::setLanguage)
	formats = new QFormatFactory(":/qxs/defaultFormats.qxf");
	QDocument::setDefaultFormatScheme(formats);
	languages = new QLanguageFactory(formats, nullptr);
	languages->addDefinitionPath(QFileInfo(findResourceFile("qxs/tex.qnfa")).path());
	// as Texstudio::Texstudio does; the completer is static on LatexEditorView and only read here
	// (its constructor requires a parent widget: the main window in the app)
	LatexCompleter *completer = new LatexCompleter(LatexParser::getInstance(), new QWidget());
	completer->setConfig(cfg->completerConfig);
	LatexEditorView::setCompleter(completer);
	tabNames0 = LatexTables::tabularNames;
	tblrNames0 = LatexTables::tblrNames;
	tabOneOpt0 = LatexTables::tabularNamesWithOneOption;
	mathTables0 = LatexTables::mathTables;
}

// first line >= from whose environment stack has a tabular-type environment, and that env
bool findTable(LatexDocument *doc, int from, int &line, Environment &env)
{
	for (int i = from; i < doc->lines(); ++i) {
		StackEnvironment st;
		doc->getEnv(i, st);
		int t = LatexTables::inTableEnv(st);
		if (t >= 0) {
			line = i;
			env = st[t];
			return env.dlh != nullptr;
		}
	}
	return false;
}
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	setup();
	LatexTables::tabularNames = tabNames0;
	LatexTables::tblrNames = tblrNames0;
	LatexTables::tabularNamesWithOneOption = tabOneOpt0;
	LatexTables::mathTables = mathTables0;

	const QString text = QString::fromUtf8(reinterpret_cast<const char *>(data), int(size));

	LatexDocuments *docs = new LatexDocuments(); // per input: its package cache starts empty
	LatexDocument *doc = new LatexDocument();
	doc->setFileName(QDir::tempPath() + "/txsfuzz-tex/input.tex"); // never written; names the root
	doc->enableSyntaxCheck(true);
	LatexEditorView *edView = new LatexEditorView(nullptr, cfg->editorConfig, doc);
	std::set<QString> packageList; // the installed-package list the app scans for; empty here
	edView->setLatexPackageList(&packageList);
	edView->document = doc;
	doc->setEditorView(edView);
	docs->addDocument(doc, false);
	languages->setLanguage(edView->editor, "input.tex");
	// as Texstudio::configureNewEditorViewEnd: edits drive the structure parser
	QObject::connect(edView->editor->document(), SIGNAL(contentsChange(int,int)), doc, SLOT(patchStructure(int,int)));
	QObject::connect(edView->editor->document(), SIGNAL(linesRemoved(QDocumentLineHandle*,int,int)), doc,
	                 SLOT(patchStructureRemoval(QDocumentLineHandle*,int,int)));
	doc->startSyntaxChecker();

	edView->editor->setText(text, false);
	waitSyntaxCheck(doc);

	// table operations, on at most 4 tables (each re-checks the document after editing it)
	int from = 0;
	for (int n = 0; n < 4; ++n) {
		int line;
		Environment env;
		if (!findTable(doc, from, line, env)) break;
		// as every table-menu handler in Texstudio (addRowCB, addColumnCB, removeColumnCB, ...):
		// "if(!doc->isEnvClosed(env)) return; // don't work on unclosed envs"
		if (doc->isEnvClosed(env)) {
			LatexTables::addColumn(env, line, 0);
			waitSyntaxCheck(doc);
		}
		if (findTable(doc, line, line, env) && doc->isEnvClosed(env)) {
			LatexTables::removeColumn(env, line, 1);
			waitSyntaxCheck(doc);
		}
		if (findTable(doc, line, line, env) && doc->isEnvClosed(env)) {
			QDocumentCursor c(doc, line, 0);
			LatexTables::addRow(c, env);
			waitSyntaxCheck(doc);
		}
		if (line < doc->lines()) { // Texstudio::alignTableCols has no isEnvClosed check
			QDocumentCursor c(doc, line, 0);
			LatexTables::alignTableCols(c);
			waitSyntaxCheck(doc);
		}
		// continue after this table's \end
		int next = line + 1;
		while (next < doc->lines()) {
			StackEnvironment st;
			doc->getEnv(next, st);
			if (LatexTables::inTableEnv(st) < 0) break;
			++next;
		}
		from = next;
	}

	// not LatexDocuments::deleteDocument: that writes caching data and runs the GUI's close path.
	docs->documents.removeAll(doc);
	delete edView; // its QEditor deletes doc, whose destructor stops and joins the SyntaxCheck thread
	delete docs;
	return 0;
}
