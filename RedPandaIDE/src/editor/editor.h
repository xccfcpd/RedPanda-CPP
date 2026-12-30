/*
 * Copyright (C) 2020-2026 Roy Qu (royqh1979@gmail.com)
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#ifndef EDITOR_H
#define EDITOR_H

#include <QObject>
#include <QMap>
#include <QThreadPool>
#include "../editoranchors.h"
#include "../utils/file.h"
#include "../utils/types.h"
#include "../utils/parsemacros.h"
#include "qsynedit/qsynedit.h"
#include "../common.h"
#include "../widgets/codecompletionpopup.h"
#include "../widgets/headercompletionpopup.h"
#include "../compiler/compilerinfo.h"
#include "../reformatter/basereformatter.h"

#define USER_CODE_IN_INSERT_POS "%INSERT%"
#define USER_CODE_IN_REPL_POS_BEGIN "%REPL_BEGIN%"
#define USER_CODE_IN_REPL_POS_END "%REPL_END%"

#include <QPointer>
#include "src/symbolusagemanager.h"

class Project;
class CppParser;
using PCppParser = std::shared_ptr<CppParser>;
class QTemporaryFile;
class QFileSystemWatcher;
class FunctionTooltipWidget;
class BreakpointModel;
class BookmarkModel;
class Settings;
class CodeSnippetsManager;
class EditorSettings;
class QMimeData;
class CodeCompletionSettings;
class ColorManager;
class IconsManager;
namespace QSynedit {
class Exporter;
}
struct TabStop {
    int x;
    int endX;
    int y;
};
using PTabStop = std::shared_ptr<TabStop>;
class Editor;

using GetSharedParserrFunc = std::function<PCppParser (ParserLanguage)>;
using GetOpennedEditorFunc = std::function<Editor *(const QString &)>;
using GetFileStreamFunc = std::function<bool (const QString&, QStringList&, int &)>;
using CanShowEvalTipFunc = std::function<bool ()>;
using RequestEvalTipFunc = std::function<bool (Editor *, const QString &)>;
using EvalTipReadyCallback = std::function<void (Editor *)>;
using GetCompilerTypeForEditorFunc = std::function<CompilerType (const Editor *)>;
using GetReformatterFunc = std::function<std::unique_ptr<BaseReformatter>(Editor *)>;
// Called after the whole content of the document has been replaced (reloaded
// from the disk, reformatted, replaced by a tool output). "content" is the new
// content of the document and "markerLineMap" maps the old lines of the
// breakpoints/bookmarks to their new ones; the implementation re-anchors the
// markers of this file in the models and syncs the marker sets back.
using ContentReplacedFunc = std::function<void (const QString& filename, bool inProject,
                                                const QStringList& content,
                                                const QMap<int,int>& markerLineMap)>;
// Called when a text undo/redo has finished. EditorManager re-anchors the
// breakpoints and restores the records of the lines the undo removed; some undo
// steps report only line deletions and never an insertion, so this is the last
// chance to put those breakpoints back.
using UndoRedoFinishedFunc = std::function<void ()>;
// Lines hold by the application outside of the breakpoint/bookmark models (the
// history of the caret positions of the file, see CaretList). The editor anchors
// them with the markers, so that they follow their code when the whole content is
// replaced. Set by EditorManager.
using GetAnchorLinesFunc = std::function<QList<int> ()>;

// Application-level undo/redo of the breakpoint toggles of an editor. The text
// undo stack of QSynEdit does not contain them, so Editor::doUndo()/doRedo()
// route to these callbacks when the last action was a breakpoint toggle.
using BreakpointHistoryFunc = std::function<bool(Editor*)>;
using BreakpointHistoryStateFunc = std::function<bool(const Editor*)>;
// answers "is this editor's file in the current project"; injected by
// EditorManager at creation - unset means never in-project (tests)
using InProjectQueryFunc = std::function<bool (const Editor *)>;

class Editor : public QSynedit::QSynEdit
{
    Q_OBJECT
public:
    enum MarginNumber {
        LineNumberMargin = 0,
        MarkerMargin = 1,
        FoldMargin = 2,
    };

    enum MarkerNumber {
        BreakpointMarker,
        ErrorMarker,
        WarningMarker
    };

    enum class QuoteStatus {
        NotQuote,
        SingleQuote,
        SingleQuoteEscape,
        DoubleQuote,
        DoubleQuoteEscape,
        RawString,
        RawStringNoEscape,
        RawStringEnd,
    };

    enum class WordPurpose {
        wpCompletion, // walk backwards over words, array, functions, parents, no forward movement
        wpEvaluation, // walk backwards over words, array, functions, parents, forwards over words, array
        wpHeaderCompletion, // walk backwards over path
        wpHeaderCompletionStart, // walk backwards over path, including start '<' or '"'
        wpDirective, // preprocessor
        wpJavadoc, //javadoc
        wpInformation, // walk backwards over words, array, functions, parents, forwards over words
        wpATTASMKeywords,
        wpKeywords
    };

    enum class TipType {
      Include, // cursor hovers above include
      Identifier, // cursor hovers above identifier
      Selection, // cursor hovers above selection
      Keyword,
      Number,
      None, // mouseover not allowed
      Error //Cursor hovers above error line/item;
    };

    struct SyntaxIssue {
        int startChar;
        int endChar;
        CompileIssueType issueType;
        QString token;
        QString hint;
    };

    using PSyntaxIssue = std::shared_ptr<SyntaxIssue>;
    using SyntaxIssueList = QVector<PSyntaxIssue>;
    using PSyntaxIssueList = std::shared_ptr<SyntaxIssueList>;

    explicit Editor(QWidget *parent=nullptr);

    ~Editor();

    //tell the compiler to prohibit copy/moving editor objects ( we should only use pointers to the editor object)
    Editor(const Editor&) = delete;
    Editor(const Editor&&) = delete;
    Editor& operator=(const Editor&) = delete;
    Editor& operator=(const Editor&&) = delete;

    const QByteArray& editorEncoding() const noexcept;
    void setEditorEncoding(const QByteArray& encoding) noexcept;
    const QByteArray& fileEncoding() const noexcept;
    void convertToEncoding(const QByteArray& encoding);
    // adopt the peer view's encoding values (no save/reload): used by
    // EditorManager to keep split views consistent
    void syncEncoding(const QByteArray &editorEncoding, const QByteArray &fileEncoding) noexcept;
    const QString& filename() const noexcept;

    bool inProject() const noexcept;
    bool isNew() const noexcept;
    // True while the whole content of the document is being replaced (reloaded
    // from the disk, reformatted, replaced by a tool output). The line
    // bookkeeping of the breakpoint/bookmark models is incremental and would
    // treat such a replacement as "every line was deleted", dropping and
    // mangling the markers of the file, so EditorManager skips it while this is
    // true - the editor itself tells the models where the markers went (see
    // ContentReplacedFunc).
    bool isReplacingContent() const noexcept;
    // True while the whole content of the document is being restored by the undo/redo
    // of a previous change (see runWholeContentChange()). The bookmark model keeps
    // what it remembered of the merges of the file while it is, because the split such
    // an undo runs reports the line a merge gave back (see BookmarkModel::moveBookmarksInFile()).
    bool isRestoringContentByUndoRedo() const noexcept;
    // True for the whole duration of any undo/redo, not only a whole-content one.
    // The breakpoint model uses it to restore the breakpoints a line deletion
    // removed when that deletion itself is undone.
    bool isUndoingOrRedoing() const noexcept;
    // True while loadFile() is reading the document from disk.  On such a
    // reload a breakpoint whose code disappeared from the file must not stay
    // attached to whatever line now has its old number.
    bool isReloadingFile() const noexcept { return mReloadingFile; }
    void setIsNew(bool isNew) noexcept { mIsNew = isNew; }

    void loadFile(QString filename = "", bool parse = true);
    void saveFile(QString filename);
    bool save(bool force=false, bool doReparse=true);
    bool saveAs(const QString& name="", bool doCheckSyntax = true);
    void rename(const QString& newName);
    void setFilename(const QString& newName);
    QString caption();

    void applySettings();
    void applyColorScheme(const QString& schemeName);
    void setAutoIndent(bool indent);
    bool autoIndent();

    void copyToClipboard() override;
    void cutToClipboard() override;
    void copyAsHTML();

    void setCaretPosition(const QSynedit::CharPos & pos);

    void addSyntaxIssues(int line, int startChar, int endChar, CompileIssueType errorType, const QString& hint);
    void clearSyntaxIssues();
    void gotoNextSyntaxIssue();
    void gotoPrevSyntaxIssue();
    bool hasPrevSyntaxIssue() const;
    bool hasNextSyntaxIssue() const;
    PSyntaxIssueList getSyntaxIssuesAtLine(int line);
    PSyntaxIssue getSyntaxIssueAtPosition(const QSynedit::CharPos& pos);
    void toggleBreakpoint(int line);
    // Adds a breakpoint without toggling: a line can hold several breakpoints (with
    // different conditions), and the new one is not removed when one already exists.
    // An empty line (or a brace) is moved to the nearest code line; the return value
    // is the line the breakpoint was really put on, so that the caller can address
    // the breakpoint it just added (see MainWindow::onAddBreakpoint()).
    int addBreakpoint(int line);
    // Empty lines have no executable code: a breakpoint set there is put on the
    // next non-empty line (or, at the end of the file, the previous one).
    int snappedBreakpointLine(int line);
    void clearBreakpoints();
    bool hasBreakpoint(int line);
    void toggleBookmark(int line);
    void addBookmark(int line);
    void removeBookmark(int line);
    bool hasBookmark(int line) const;
    void clearBookmarks();
    void removeActiveBreakpoint();
    void setActiveBreakpoint(int line);
    QString getPreviousWordAtPositionForSuggestion(const QSynedit::CharPos& p,
                                                   QSynedit::TokenType &tokenType);
    QString getPreviousWordAtPositionForCompleteFunctionDefinition(const QSynedit::CharPos& p) const;
    void reformat(bool doReparse=true, bool notify=true, bool asynchronous=true);
    void replaceContent(const QString &newContent, bool doReparse=true);
    void trimTrailingSpaces();
    void checkSyntaxInBack();
    void gotoDeclaration(const QSynedit::CharPos& pos);
    void gotoDefinition(const QSynedit::CharPos& pos);
    PStatement resolveClassOrConstructorAt(
            const PStatement &statement, const QSynedit::CharPos &pos);
    QString getParserHint(const QStringList& expression, const QSynedit::CharPos& p);
    // Explicit reparse; also aligns mLineCount / mModifiedYetNotReparse baseline.
    void reparse();
    void refreshAnalysis();
    void reparseTodo();
    bool autoReparseEnabled() const { return mAutoReparseEnabled; }
    // Strictly scoped suppression switch. Allowed to set false ONLY for:
    // 1) EditorManager::beginUpdate/endUpdate batch windows;
    // 2) cross-editor text transactions (applyRename, Find-in-Files batch replace);
    // 3) Editor::trimTrailingSpaces (trailing whitespace does not affect AST);
    // 4) self-managed preview widgets (editDemo) that reparse manually.
    // Single-file commands (reformat/save/searchReplace etc.) must NOT wrap it.
    void setAutoReparseEnabled(bool enabled) { mAutoReparseEnabled = enabled; }
    void insertString(const QString& value, bool moveCursor);
    void insertCodeSnippet(const QString& code);
    void print();
    void exportAsRTF(const QString& rtfFilename);
    void exportAsHTML(const QString& htmlFilename);
    void resetBreakpoints(BreakpointModel *model);
    bool notParsed();
    void breakLine();
    void deleteWord();
    void deleteToWordStart();
    void deleteToWordEnd();
    void deleteLine();
    void duplicate();
    void deleteToEOL();
    void deleteToBOL();
    void gotoBlockStart();
    void gotoBlockEnd();
    void showCodeCompletion();

    QStringList getOwnerExpressionAndMemberAtPositionForCompletion(
            const QSynedit::CharPos& pos,
            QString& memberOperator,
            QStringList& memberExpression);
    QString getWordForCompletionSearch(const QSynedit::CharPos& pos,bool permitTilde);
    void resetBookmarks(BookmarkModel *model);

    const PCppParser &parser() const;

    void tab() override;

    void pageUp() { processCommand(QSynedit::EditCommand::PageUp); }
    void pageDown() { processCommand(QSynedit::EditCommand::PageDown); }
    void gotoLineStart() { processCommand(QSynedit::EditCommand::LineStart); }
    void gotoLineEnd() { processCommand(QSynedit::EditCommand::LineEnd); }
    void gotoPageStart() { processCommand(QSynedit::EditCommand::PageTop); }
    void gotoPageEnd() { processCommand(QSynedit::EditCommand::PageBottom); }
    void gotoFileStart() { processCommand(QSynedit::EditCommand::FileStart); }
    void gotoFileEnd() { processCommand(QSynedit::EditCommand::FileEnd); }
    void toggleReadonly();

    void pageUpAndSelect() { processCommand(QSynedit::EditCommand::SelPageUp); }
    void pageDownAndSelect() { processCommand(QSynedit::EditCommand::SelPageDown); }
    void selectToLineStart() { processCommand(QSynedit::EditCommand::SelLineStart); }
    void selectToLineEnd() { processCommand(QSynedit::EditCommand::SelLineEnd); }
    void selectToPageStart() { processCommand(QSynedit::EditCommand::SelPageTop); }
    void selectToPageEnd() { processCommand(QSynedit::EditCommand::SelPageBottom); }
    void selectToFileStart() { processCommand(QSynedit::EditCommand::SelFileStart); }
    void selectToFileEnd() { processCommand(QSynedit::EditCommand::SelFileEnd); }

    const std::shared_ptr<QHash<StatementKind, std::shared_ptr<ColorSchemeItem> > > &statementColors() const;
    void setStatementColors(const std::shared_ptr<QHash<StatementKind, std::shared_ptr<ColorSchemeItem> > > &newStatementColors);

    const QDateTime &hideTime() const;
    void setHideTime(const QDateTime &newHideTime);

    bool canAutoSave() const;
    void setCanAutoSave(bool newCanAutoSave);

    quint64 lastFocusOutTime() const;

    FileType fileType() const;
    void setFileType(FileType newFileType, bool parse = true);
    // adopt the peer view's file type without switching the syntaxer
    // (the syntaxer is shared via the document and already switched)
    void syncFileTypeFromPeer(FileType newFileType);
    const QString &contextFile() const;
    void setContextFile(const QString &newContextFile, bool parse = true);
    Editor *syntaxCheckTargetEditor();
    ParserLanguage calcParserLanguage() const;
    // Parser is injected by the owner (EditorManager for managed tabs, widget for previews).
    // Editor only decides when to reparse and never pulls a parser by itself.
    void setCppParser(PCppParser parser);

    bool autoBackupEnabled() const;
    void setAutoBackupEnabled(bool newEnableAutoBackup);

    FunctionTooltipWidget *functionTooltip() const;
    void setFunctionTooltip(FunctionTooltipWidget *newFunctionTooltip);

    HeaderCompletionPopup *headerCompletionPopup() const;
    void setHeaderCompletionPopup(HeaderCompletionPopup *newHeaderCompletionPopup);

    CodeCompletionPopup *completionPopup() const;
    void setCompletionPopup(CodeCompletionPopup *newCompletionPopup);
    void setSymbolUsageManager(SymbolUsageManager *manager);

    const GetSharedParserrFunc &getSharedParserFunc() const;
    void setGetSharedParserFunc(const GetSharedParserrFunc &newSharedParserProviderCallBack);

    const GetOpennedEditorFunc &getOpennedEditorFunc() const;
    void setGetOpennedFunc(const GetOpennedEditorFunc &newOpennedEditorProviderCallBack);

    const GetFileStreamFunc &getFileStreamCallBack() const;
    void setGetFileStreamCallBack(const GetFileStreamFunc &newGetFileStreamCallBack);

    const RequestEvalTipFunc &requestEvalTipFunc() const;
    void setRequestEvalTipFunc(const RequestEvalTipFunc &newRequestEvalTipFunc);

    const EvalTipReadyCallback &evalTipReadyCallback() const;
    void setEvalTipReadyCallback(const EvalTipReadyCallback &newEvalTipReadyCallback);

    CodeSnippetsManager *codeSnippetsManager() const;
    void setCodeSnippetsManager(CodeSnippetsManager *newCodeSnippetsManager);

    QFileSystemWatcher *fileSystemWatcher() const;
    void setFileSystemWatcher(QFileSystemWatcher *newFileSystemWatcher);

    const CanShowEvalTipFunc &canShowEvalTipFunc() const;
    void setCanShowEvalTipFunc(const CanShowEvalTipFunc &newCanShowEvalTipFunc);

    void setEditorSettings(const EditorSettings *newEditorSettings);

    // word wrap is a per-editor state (the global setting is only the
    // default for newly created editors)
    bool wordWrap() const;
    void setWordWrap(bool value);

    void setCodeCompletionSettings(const CodeCompletionSettings *newCodeCompletionSettings);
#ifdef ENABLE_SDCC
    const GetCompilerTypeForEditorFunc &getCompilerTypeForEditorFunc() const;
    void setGetCompilerTypeForEditorFunc(const GetCompilerTypeForEditorFunc &newGetCompilerTypeForEditorFunc);
#endif

    const GetReformatterFunc &getReformatterFunc() const;
    void setGetReformatterFunc(const GetReformatterFunc &newGetReformatterFunc);

    const GetMacroVarsFunc &getMacroVarsFunc() const;
    void setGetMacroVarsFunc(const GetMacroVarsFunc &newGetMacroVarsFunc);

    void setContentReplacedFunc(const ContentReplacedFunc &newContentReplacedFunc);
    void setUndoRedoFinishedFunc(const UndoRedoFinishedFunc &newUndoRedoFinishedFunc);

    void setAnchorLinesFunc(const GetAnchorLinesFunc &newGetAnchorLinesFunc);

    void setBreakpointHistoryFuncs(const BreakpointHistoryFunc &undoFunc,
                                   const BreakpointHistoryFunc &redoFunc,
                                   const BreakpointHistoryStateFunc &canUndoFunc = {},
                                   const BreakpointHistoryStateFunc &canRedoFunc = {});
    // Whether Ctrl+Z/Ctrl+Y would undo/redo a breakpoint toggle rather than text.
    bool canUndoBreakpoint() const;
    bool canRedoBreakpoint() const;

signals:
    void fileSaving(Editor *e, const QString& filename);
    void fileSaveError(Editor *e, const QString& filename, const QString& reason);
    void fileSaved(Editor *e, const QString& filename);
    void fileRenamed(Editor *e, const QString& oldFilename, const QString& newFilename);
    void fileSaveAsed(Editor *e, const QString& oldFilename, const QString& newFilename);
    void breakpointAdded(const Editor *e, int line, const QString& fingerprint);
    void breakpointRemoved(const Editor *e, int line);
    void breakpointsCleared(const Editor *e);
    void syntaxCheckRequested(Editor *e);
    void parseTodoRequested(const QString& filename, bool inProject);
    void openFileRequested(const QString& filename, FileType fileType, const QString& contextFile , const QSynedit::CharPos& caretPos);
    void symbolChoosed(const QString& filename, int usageCount);
    void fileEncodingChanged(Editor *e);
    void editorEncodingChanged(Editor *e);
    void fileTypeChanged(Editor *e);
    void showOccured(Editor *e);
    void focusInOccured(Editor *e);
    void closeOccured(Editor *e);
    void hideOccured(Editor *e);
    void fontSizeChangedByWheel(int newSize);
public slots:
    void onTipEvalValueReady(const QString& value);

private slots:
    void onStatusChanged(QSynedit::StatusChanges changes);
    void onGutterClicked(Qt::MouseButton button, int x, int y, int line);
    void onFunctionTipsTimer();
    void onAutoBackupTimer();
    void onTooltipTimer();
    void onParseFinished();

private:
    enum class LexicalRegion {
        Code,
        StringLiteral,
        CharacterLiteral,
        Comment,
        Preprocessor
    };
    struct LexicalPosition {
        LexicalRegion region;
        int tokenStart;
        int tokenEnd;
        bool tokenClosed;
    };
    enum class CompletionContextKind {
        None,
        HeaderName,
        PreprocessorDirective,
        InStringLiteral,
        InCharacterLiteral,
        InComment,
        DocumentationTag,
        TypeName,
        KeywordContinuation,
        UsingName,
        NamespaceName,
        LabelName,
        MacroName,
        LiteralOperatorName,
        DeclaratorName,
        FunctionDefinitionName,
        Expression,
        MemberName
    };
    struct CompletionContext {
        CompletionContextKind kind;
        QString prefix;
    };
    LexicalPosition lexicalPositionAt(const QSynedit::CharPos &pos) const;
    CompletionContext completionContextAt(const QSynedit::CharPos &pos) const;
    void updateCompletionAt(const QSynedit::CharPos &pos, bool explicitRequest = false);

    std::unique_ptr<QMimeData> createCopyMimeData();
    bool completionPopupVisible() const;
    bool headerCompletionPopupVisible() const;
    bool functionTooltipVisible() const;
    bool isBraceChar(QChar ch) const;
    bool shouldOpenInReadonly();
    QChar getCurrentChar();
    bool handleSymbolCompletion(QChar key);
    bool handleParentheseCompletion();
    bool handleParentheseCompletionForSelection();
    bool handleParentheseSkip(QuoteStatus status);
    bool handleBracketCompletion();
    bool handleBracketCompletionForSelection();
    bool handleBracketSkip(QuoteStatus status);
    bool handleMultilineCommentCompletion(QuoteStatus status);
    bool handleBraceCompletion(QuoteStatus status);
    bool handleBraceSkip(QuoteStatus status);
    bool handleSemiColonSkip(QuoteStatus status);
    bool handlePeriodSkip(QuoteStatus status);
    bool handleSingleQuoteCompletion(QuoteStatus status);
    bool handleDoubleQuoteCompletion(QuoteStatus status);
    bool handleGlobalIncludeCompletion(QuoteStatus status);
    bool handleGlobalIncludeSkip(QuoteStatus status);

    bool handleCodeCompletion(QChar key);
    void undoSymbolCompletion(const QSynedit::CharPos &pos);
    QuoteStatus getQuoteStatus();

    void showCompletion(const QString& preWord, bool autoComplete, CodeCompletionType type);
    void showHeaderCompletion(bool autoComplete, bool forceShow=false);

    void initAutoBackup();
    void saveAutoBackup();
    void cleanAutoBackup();

    bool testInFunc(const QSynedit::CharPos& pos);

    void completionInsert(bool appendFunc=false);

    void headerCompletionInsert();

    bool onCompletionKeyPressed(QKeyEvent* event);
    bool onHeaderCompletionKeyPressed(QKeyEvent* event);
    bool onCompletionInputMethod(QInputMethodEvent *event);

    TipType getTipType(QPoint point, QSynedit::CharPos& pos);
    void cancelHint();
    QString getHeaderFileHint(const QString& s, bool fromNext);
    void showDebugHint(const QString& s,int line);
    QString getErrorHint(const PSyntaxIssue& issue);
    QString getHintForFunction(const PStatement& statement,
                               const QString& filename, int line);
    QString getHintForFunction(const EvalResult &result,
                               const QString& filename, int line);
    QStringList hintCallExpression(const QStringList &expression,
                                   const QSynedit::CharPos &pos) const;

    void updateFunctionTip(bool showTip);
    void clearUserCodeInTabStops();
    void popUserCodeInTabStops();
    void setExporterHighlightHandler(QSynedit::Exporter &exporter,
                                     const QSynedit::PSyntaxer &syntaxer,
                                     const QString &schemeName,
                                     bool useEditorColors);
    void onScrollBarValueChanged();
    void updateHoverLink(int line);
    void cancelHoverLink();

    QSize calcCompletionPopupSize();
    void doSetFileType(FileType newFileType);

    void openFileInContext(const QString& filename, const QSynedit::CharPos& caretPos);

    int previousIdChars(const QSynedit::CharPos &pos);

    // After the content has been reformatted or replaced, line numbers can't be
    // used to locate the caret/breakpoints/bookmarks any more: formatters merge
    // and split lines. These helpers find those lines back by their text; the
    // anchoring itself is in EditorAnchors (see editoranchors.h), so that it can be
    // tested without a document. Line numbers are 0-based here, like everywhere
    // else in the editor.
    QString lineNonWhitespace(int line) const;
    ReformatAnchor lineAnchor(int line) const;
    QMap<int,int> remapLinesByAnchor(const QMap<int,ReformatAnchor>& anchors) const;
    // Replaces the whole content of the document: remaps the caret, the first
    // displayed line and the markers of the file in a single pass (they follow the
    // code they are on), tells the models that the content has been replaced, and
    // hands the resulting old line -> new line map back to the caller.
    QMap<int,int> replaceContentAndRemap(const QString& newContent, bool doReparse);
    // Applies the result of an asynchronous reformat on the GUI thread (see
    // reformat()). "generation" is the reformat the result belongs to: a result
    // of a reformat that a newer one has replaced (the synchronous one a save
    // starts, see reformat()) is stale and is ignored.
    void finishReformat(const QString& newContent, const QString& errorMessage, bool isOk,
                        const QString& sourceText, bool doReparse, bool notify,
                        quint64 generation);
    // Anchors of the breakpoints and the bookmarks that the models hold for this
    // file, so they can be found back after the whole content has been replaced.
    QMap<int,ReformatAnchor> markerAnchors() const;
    // The same, plus the lines the application holds outside of the models (the
    // history of the caret positions of the file): everything that has to follow
    // the code it is on when the whole content is replaced.
    QMap<int,ReformatAnchor> anchorLines() const;
    // Tells the models that the whole content of this file has been replaced (see
    // ContentReplacedFunc), so that they move / re-anchor the markers of the file
    // on the code they were set on.
    void onContentReplaced(const QMap<int,int>& markerLineMap);
    // Runs "action" (a change of the whole content of the document: the undo/redo
    // of a code formatting or of a tool output replacement) with the markers of
    // the file kept on their code, instead of letting the models do their
    // incremental line bookkeeping on it (see isReplacingContent()).
    void runWholeContentChange(const std::function<void()>& action);

private:
    bool mInited;
    // set while a reformat is running, to ignore re-entrant calls. A save that
    // needs the formatted content abandons the running one (see reformat()).
    bool mIsReformatting = false;
    // Identifies the reformat the editor is waiting for: a result of an older
    // reformat must not be applied once a newer one has replaced it.
    quint64 mReformatGeneration = 0;
    // Depth of the whole-content replacements that are running (see
    // isReplacingContent()): a counter, so that a replacement started while
    // another one runs doesn't clear the flag the other one relies on.
    int mReplacingContentDepth = 0;
    // Set while the replacement that is running is the undo/redo of a previous
    // change (see isRestoringContentByUndoRedo()).
    bool mContentRestoredByUndoRedo = false;
    // Set for the whole duration of doUndo()/doRedo(), including the ordinary
    // line-by-line ones (see isUndoingOrRedoing()).
    bool mUndoingOrRedoing = false;
    bool mReloadingFile = false;
    QDateTime mBackupTime;
    QFile* mBackupFile;
    QByteArray mEditorEncoding; // the encoding type set by the user
    QByteArray mFileEncoding; // the real encoding of the file (auto detected)
    QString mFilename;
    //QTabWidget* mParentPageControl;
    bool mIsNew;
    // per-editor word wrap (initialized from the global default at
    // setEditorSettings; toggled per editor via the View menu)
    bool mWordWrap = false;

    bool mCodeCompletionEnabled;
    bool mAutoReparseEnabled = true;
    quint64 mReparseRequestCount = 0;


    QMap<int,PSyntaxIssueList> mSyntaxIssues;
    QColor mSyntaxErrorColor;
    QColor mSyntaxWarningColor;
    QColor mActiveBreakpointForegroundColor;
    QColor mActiveBreakpointBackgroundColor;
    QColor mBreakpointForegroundColor;
    QColor mBreakpointBackgroundColor;
    QColor mCurrentHighlighWordForeground;
    QColor mCurrentHighlighWordBackground;
    int mSyntaxErrorLine;
    int mLineCount;
    QSet<int> mBreakpointLines;
    BreakpointHistoryFunc mBreakpointUndoFunc;
    BreakpointHistoryFunc mBreakpointRedoFunc;
    BreakpointHistoryStateFunc mBreakpointCanUndoFunc;
    BreakpointHistoryStateFunc mBreakpointCanRedoFunc;
    // True while the last user action was a breakpoint toggle: Ctrl+Z/Ctrl+Y
    // must then be routed to the breakpoint history, not to the text undo stack.
    bool mLastActionWasBreakpoint = false;
    // True when the last action undone was a breakpoint toggle: the next redo is
    // that toggle, while the next undo is the text again.
    bool mLastUndoWasBreakpoint = false;
    QSet<int> mBookmarkLines;
    int mActiveBreakpointLine;
    PCppParser mParser;
    CodeCompletionPopup *mCompletionPopup;
    QPointer<SymbolUsageManager> mSymbolUsageManager = nullptr;
    HeaderCompletionPopup *mHeaderCompletionPopup;
    FunctionTooltipWidget *mFunctionTooltip;
    QString mCurrentWord;
    QString mCurrentDebugTipWord;
    TipType mCurrentTipType;
    QString mOldHighlightedWord;
    QString mCurrentHighlightedWord;
    QDateTime mHideTime;
    bool mAutoBackupEnabled;

    bool mSaving;
    bool mModifiedYetNotReparse;
    int mXOffsetSince;
    int mTabStopBegin;
    int mTabStopEnd;
    int mTabStopY;
    bool mCanAutoSave;
    QString mLineBeforeTabStop;
    QString mLineAfterTabStop;
    QList<PTabStop> mUserCodeInTabStops;
    QSynedit::CharPos mHighlightCharPos1;
    QSynedit::CharPos mHighlightCharPos2;
    std::shared_ptr<QHash<StatementKind, std::shared_ptr<ColorSchemeItem> > > mStatementColors;
    QTimer mFunctionTipTimer;
    QTimer mAutoBackupTimer;
    QTimer mTooltipTimer;
    int mHoverModifiedLine;
    int mWheelAccumulatedDelta;
    bool mCtrlClicking;
    FileType mFileType;
    QString mContextFile;

    friend class MainWindow;
    friend class TestEditorDisplay;
    friend class TestEditorSymbolCompletion;
    friend class TestEditorGeneral;
    QHash<QString,StatementKind> mIdCache;
    qint64 mLastFocusOutTime;

    CodeSnippetsManager *mCodeSnippetsManager;

    GetOpennedEditorFunc mGetOpennedEditorFunc;
    GetFileStreamFunc mGetFileStreamFunc;
    CanShowEvalTipFunc mCanShowEvalTipFunc;
    RequestEvalTipFunc mRequestEvalTipFunc;
    EvalTipReadyCallback mEvalTipReadyCallback;
    GetReformatterFunc mGetReformatterFunc;
    GetMacroVarsFunc mGetMacroVarsFunc;
    ContentReplacedFunc mContentReplacedFunc;
    UndoRedoFinishedFunc mUndoRedoFinishedFunc;
    GetAnchorLinesFunc mGetAnchorLinesFunc;
    InProjectQueryFunc mInProjectQueryFunc;
#ifdef ENABLE_SDCC
    GetCompilerTypeForEditorFunc mGetCompilerTypeForEditorFunc;
#endif
    QFileSystemWatcher *mFileSystemWatcher;

    ColorManager *mColorManager;
    IconsManager *mIconsManager;
    const EditorSettings *mEditorSettings;
    const CodeCompletionSettings *mCodeCompletionSettings;

    // SynEdit interface
protected:
    void onGutterPaint(QPainter &painter, int line, int x, int y) override;
    void onGetEditingAreas(int line, QSynedit::EditingAreaList &areaList) override;
    bool onGetSpecialLineColors(int line, QColor &foreground, QColor &backgroundColor) override;
    void preparePaintHighlightTokens(int line, QSynedit::PaintHighlightTokenList &tokens);
    void prepareHighlightTokens(
            int line, QSynedit::PaintHighlightTokenList &tokens,
            const QSynedit::PConstSyntaxer &highlightSyntaxer,
            const std::shared_ptr<QHash<StatementKind, std::shared_ptr<ColorSchemeItem> > > &statementColors,
            bool includeTransientHighlights);
    struct HighlightLineContext {
        bool inActiveBranch = true;
        bool isIncludeLine = false;
        QString lineContent;
        QVector<QString> cacheKeys;
    };
    void prepareHighlightToken(
            int line, int ch, QSynedit::PaintHighlightToken &token,
            const PStatement *resolvedStatement,
            const QSynedit::PConstSyntaxer &highlightSyntaxer,
            const std::shared_ptr<QHash<StatementKind, std::shared_ptr<ColorSchemeItem> > > &statementColors,
            bool includeTransientHighlights,
            const HighlightLineContext *lineContext = nullptr,
            int tokenIndex = -1);
    // An undo/redo of a change that covered the whole content of the document (a
    // code formatting, a tool output replacement) must not be reported to the
    // models as a plain line deletion: the markers are put back on their code, see
    // runWholeContentChange().
    void doUndo() override;
    void doRedo() override;

    // QObject interface
public:
    bool event(QEvent *event) override;

    bool codeCompletionEnabled() const;

    void setInProjectQueryFunc(const InProjectQueryFunc &newInProjectQueryFunc);

    ColorManager *colorManager() const;
    void setColorManager(ColorManager *newColorManager);

    IconsManager *iconsManager() const;
    void setIconsManager(IconsManager *newIconsManager);

protected:
    // QWidget interface
    void wheelEvent(QWheelEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *) override;
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void resizeEvent(QResizeEvent *event) Q_DECL_OVERRIDE;
};

/**
 * @brief Gets the word around a caret-style (gap) position.
 *
 * @p p.ch is treated as a caret gap index: the word is formed by scanning
 * backwards from p.ch-1 and (for wpEvaluation/wpInformation) forwards from
 * p.ch. For an identifier spanning [begin, end), any p.ch in [begin, end]
 * yields the same word. Completion-oriented purposes (wpKeywords,
 * wpDirective, wpJavadoc, wpATTASMKeywords, wpHeaderCompletion,
 * wpHeaderCompletionStart) only scan backwards, i.e. they assume the caret
 * is at the end of the word.
 *
 * On failure (p not in document) returns an empty string and sets
 * pWordBegin/pWordEnd to p unchanged.
 */
QString getWordAtPosition(QSynedit::QSynEdit* editor,
                          const QSynedit::CharPos& p,
                          QSynedit::CharPos& pWordBegin,
                          QSynedit::CharPos& pWordEnd,
                          Editor::WordPurpose purpose);


#endif // EDITOR_H
