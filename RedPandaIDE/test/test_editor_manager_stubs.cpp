#include "src/mainwindow.h"
#include "src/settings.h"
#include "src/project.h"
#include "src/visithistorymanager.h"
#include "src/debugger/debugger.h"
#include "src/reformatter/astyleformatter.h"
#include "src/utils/parser.h"
#include "src/parser/cppparser.h"
#include <QVector>

MainWindow *pMainWindow = nullptr;

const QMetaObject Debugger::staticMetaObject = QMetaObject{};
// Debug builds resolve these metaobjects for the function-pointer connections
// installed by EditorManager; the real classes are not part of test-editor.
const QMetaObject TodoParser::staticMetaObject = QMetaObject{};
const QMetaObject MainWindow::staticMetaObject = QMetaObject{};

void Debugger::addBreakpoint(int, const QString &, bool, const QString &) {}
void Debugger::removeBreakpoint(int, const QString &, bool) {}
void Debugger::deleteBreakpoints(const QString &, bool) {}
void Debugger::setIsForProject(bool) {}
void Debugger::evalValueReady(const QString &) {}
void Debugger::evalExpression(const QString &) {}
bool Debugger::executing() { return false; }
bool Debugger::inferiorRunning() { return false; }
bool Debugger::commandRunning() const { return false; }

std::shared_ptr<BreakpointModel> Debugger::breakpointModel()
{
    return {};
}

QVector<CppParser *> g_reconfiguredParsersForTest;

void reconfigureCppParser(std::shared_ptr<CppParser> parser, const QStringList &, int)
{
    if (parser) {
        g_reconfiguredParsersForTest.append(parser.get());
        parser->resetForReuse();
    }
}

SettingsPersistor &stubPersistor()
{
    static SettingsPersistor persistor("test-editor-manager-stubs.ini");
    return persistor;
}

EditorSettings &Settings::editor()
{
    static EditorSettings settings(&stubPersistor());
    return settings;
}

CodeCompletionSettings &Settings::codeCompletion()
{
    static CodeCompletionSettings settings(&stubPersistor());
    return settings;
}

CodeFormatterSettings &Settings::codeFormatter()
{
    static CodeFormatterSettings settings(&stubPersistor());
    return settings;
}

EnvironmentSettings &Settings::environment()
{
    static DirSettings dirs(&stubPersistor());
    static EnvironmentSettings settings(&stubPersistor(), &dirs);
    return settings;
}

Debugger *MainWindow::debugger() const { return nullptr; }
BookmarkModel *MainWindow::bookmarkModel() const { return nullptr; }
TodoModel *MainWindow::todoModel() { return nullptr; }
std::shared_ptr<Project> MainWindow::project() { return {}; }
QFileSystemWatcher *MainWindow::fileSystemWatcher() { return nullptr; }
OJProblemSetModel *MainWindow::getOJProblemSetModel() const { return nullptr; }
ColorManager *MainWindow::colorManager() const { return nullptr; }
IconsManager *MainWindow::iconsManager() const { return nullptr; }
CodeSnippetsManager *MainWindow::codeSnippetManager() const { return nullptr; }
FunctionTooltipWidget *MainWindow::functionTip() const { return nullptr; }
CodeCompletionPopup *MainWindow::completionPopup() const { return nullptr; }
HeaderCompletionPopup *MainWindow::headerCompletionPopup() const { return nullptr; }
SymbolUsageManager *MainWindow::symbolUsageManager() const { return nullptr; }

const PTodoParser &MainWindow::todoParser() const
{
    static const PTodoParser parser;
    return parser;
}

const std::shared_ptr<QHash<StatementKind, std::shared_ptr<ColorSchemeItem>>> &MainWindow::statementColors() const
{
    static const std::shared_ptr<QHash<StatementKind, std::shared_ptr<ColorSchemeItem>>> colors;
    return colors;
}

const std::shared_ptr<VisitHistoryManager> &MainWindow::visitHistoryManager() const
{
    static const std::shared_ptr<VisitHistoryManager> manager;
    return manager;
}

CaretList &MainWindow::caretList()
{
    static CaretList list;
    return list;
}

bool MainWindow::isClosingAll() const { return false; }
bool MainWindow::isQuitting() const { return false; }
bool MainWindow::closingProject() const { return false; }
void MainWindow::updateStatusbarForLineCol(const Editor *) {}
void MainWindow::updateForStatusbarModeInfo(const Editor *) {}
void MainWindow::updateEditorActions(const Editor *) {}
void MainWindow::updateCaretActions() {}
void MainWindow::rebuildOpenedFileHisotryMenu() {}
void MainWindow::updateClassBrowserForEditor(Editor *) {}
void MainWindow::onFileSaved(const QString &, bool) {}
void MainWindow::updateEditorSettings() {}
void MainWindow::setProjectCurrentFile(const QString &) {}
void MainWindow::openFileWithContext(const QString &, FileType, QString,
                                     const QSynedit::CharPos &) {}
void MainWindow::onEditorContextMenu(const QPoint &) {}
void MainWindow::removeInfosForEditor() {}
void MainWindow::refreshInfosForEditor(Editor *) {}
void MainWindow::updateForEncodingInfo(const Editor *) {}
void MainWindow::updateForLineEndingInfo(const Editor *) {}
void MainWindow::updateForIndentInfo(const Editor *) {}
void MainWindow::checkSyntaxInBack(Editor *) {}
void MainWindow::logToolsOutput(const QString &) {}

QMap<QString, QString> MainWindow::macroVariables()
{
    return {};
}

void TodoParser::parseFile(const QString &, bool) {}

void TodoModel::setIsForProject(bool) {}


void OJProblemSetModel::updateProblemAnswerFilename(const QString &, const QString &) {}

bool VisitHistoryManager::addFile(const VisitRecord &)
{
    return false;
}

bool Project::inProject(const QString &) const
{
    return false;
}

bool Project::inProject(const Editor *) const
{
    return false;
}

PProjectUnit Project::findUnit(const Editor *) const
{
    return {};
}

PProjectUnit Project::findUnit(const QString &) const
{
    return {};
}

const QByteArray &ProjectUnit::encoding() const
{
    static const QByteArray empty;
    return empty;
}

ProjectOptions &Project::options()
{
    alignas(ProjectOptions) static unsigned char storage[sizeof(ProjectOptions)];
    return *reinterpret_cast<ProjectOptions *>(storage);
}

void Project::closeUnit(PProjectUnit &) {}

QString Project::directory() const
{
    return {};
}

PCppParser Project::cppParser()
{
    return {};
}

void ProjectUnit::setRealEncoding(const QByteArray &) {}


ProcessOutput runAndGetOutput(const QString &, const QString &, const QStringList &,
                              const QByteArray &, bool, bool,
                              const QProcessEnvironment &)
{
    return {};
}

QStringList getExecutableSearchPaths()
{
    return {};
}

// Additional stubs required by the merged upstream + custom EditorManager code.
QString findProgramInPath(const QString &) { return {}; }
ProjectModel* Project::model() { return nullptr; }
void ProjectModel::refreshIcon(const QString &) {}
DirSettings &Settings::dirs()
{
    qFatal("Settings::dirs() is not available in the editor test stub");
    static DirSettings *dummy = nullptr;
    return *dummy;
}
bool Debugger::isForProject() const { return false; }
Editor* Project::unitEditor(const PProjectUnit &) const { return nullptr; }
Editor* Project::unitEditor(const ProjectUnit *) const { return nullptr; }
void Debugger::deleteBreakpoints(bool) {}
void Debugger::removeBreakpoint(int, bool) {}
