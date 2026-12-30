/*
 * Copyright (C) 2020-2022 Roy Qu (royqh1979@gmail.com)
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
#ifndef EDITORMANAGER_H
#define EDITORMANAGER_H

#include <QTabWidget>
#include <QSplitter>
#include <QWidget>
#include <QRecursiveMutex>
#include <QHash>
#include <QPointer>
#include <QScopedValueRollback>
#include <QDateTime>
#include <QTimer>
#include <functional>
#include "utils.h"
#include "editor/editor.h"
#include "reformatter/astyleformatter.h"
#include "reformatter/clangformatreformatter.h"
#include "debugger/debuggermodels.h"

class MainWindow;
class Project;

struct EditorOpenRequest {
    QString filename;
    QByteArray encoding;
    QTabWidget *page = nullptr;
    FileType fileType = FileType::None;
    QString contextFile;
    int readOnly = -1;
    bool applyLayout = false;
    int caretX = 0;
    int caretY = 0;
    int topLine = 0;
    int topSegment = 0;
    int left = 0;
    int wordWrap = -1;
    bool focused = false;
};
class EditorManager : public QObject
{
    Q_OBJECT
public:
    enum class LayoutShowType{
        lstLeft,
        lstRight,
        lstBoth
    };

    explicit EditorManager(QTabWidget* leftPageWidget,
                        QTabWidget* rightPageWidget,
                        QSplitter* splitter,
                        QWidget* panel, QObject* parent = nullptr);

    Editor* newEditor(const QString& filename, const QByteArray& encoding,
                      FileType fileType, const QString& contextFile,
                     bool newFile,
                     QTabWidget* page=nullptr);

    Editor* openFile(QString filename, bool activate=true, FileType fileType=FileType::None,
                     const QString &contextFile = QString(),
                     const QByteArray &encoding = QByteArray(), QTabWidget *page = nullptr);
    void openFiles(const QStringList &files);
    void openFiles(const QList<EditorOpenRequest> &requests, bool restoreSplitVisibleTabs = false);

    Editor* getEditor(int index=-1, QTabWidget* tabsWidget=nullptr) const;

    // true if the editor is managed (currently in a panel) and its file
    // belongs to the open project; injected into Editor::inProject
    bool isProjectFile(const Editor *e) const;

    bool closeEditor(Editor* editor, bool transferFocus=true, bool force=false);

    bool swapEditor(Editor* editor);
    // create a second, fully peer view of the editor in the other panel,
    // sharing the same QSynedit::Document; returns nullptr if the editor
    // already has a peer view
    Editor* splitEditor(Editor* editor);
    // the other view sharing the editor's document (always lives in the
    // other panel); nullptr if there is none
    Editor* peerOf(const Editor *editor) const;
    void activeEditor(Editor *e, bool focus);
    void activeEditorAndSetCaret(Editor *e, QSynedit::CharPos pos);

    void saveAll();
    bool saveAllForClose(bool force);
    bool saveAllForProject();

    bool projectEditorsModified();
    void clearProjectEditorsModified();

    // Application-level undo/redo of the breakpoint toggles (see
    // Editor::setBreakpointHistoryFuncs()).
    struct BreakpointHistoryAction {
        enum Kind { Added, Removed, ClearedAll };
        Kind kind = Added;
        PBreakpoint breakpoint;
        QList<PBreakpoint> breakpoints;
        bool forProject = false;
        // Depth of the editor's text undo stack when the toggle happened.
        // Together with a GroupBreak inserted at the same point this gives the
        // breakpoint toggles and text edits one chronological undo/redo order.
        int undoDepthAtCreation = 0;
    };
    QHash<const Editor*, QList<BreakpointHistoryAction>> mBreakpointUndo;
    QHash<const Editor*, QList<BreakpointHistoryAction>> mBreakpointRedo;
    bool mRestoringBreakpointAction = false;
    // The last breakpoint history action belongs to the table (no open editor).
    bool mLastBreakpointActionWasUnbound = false;
    // A refresh has been queued by requestUpdateEditorBreakpoints().
    bool mUpdateEditorBreakpointsPending = false;
    bool undoBreakpointAction(Editor* e);
    bool redoBreakpointAction(Editor* e);
    bool canUndoBreakpointAction(const Editor* e) const;
    bool canRedoBreakpointAction(const Editor* e) const;
    void recordBreakpointAction(const Editor* e, bool added,
                                const PBreakpoint& breakpoint, bool forProject);
    void clearBreakpointHistory(const Editor* e);

    bool closeAll(bool force = false);
    bool closeOthers(Editor* editor);

    void forceCloseEditor(Editor* editor);

    Editor* getOpenedEditor(const QString &filename) const;

    bool getContentFromOpenedEditor(const QString& filename, QStringList& buffer, int &version) const;
    int getVersionOfOpenedEditor(const QString &filename) const;

    void getVisibleEditors(Editor*& left, Editor*& right) const;
    void updateLayout();
    // The pages of the two tab widgets. QTabWidget::widget(i) returns nullptr while
    // a tab is being removed: the page leaves the internal stack before the tab is
    // removed from the tab bar, so count() and the pages disagree for a moment.
    // A snapshot may outlive callbacks that close editors (closeOthers,
    // auto-save, parsing): QPointer entries become null instead of dangling.
    QList<QPointer<Editor>> openedEditors() const;

    MainWindow * mainWindow();


    QTabWidget *findPageControlForEditor(Editor *e) const;

    void updateEditorBookmarks();
    void updateEditorBreakpoints();
    // Remove the breakpoint selected in the breakpoint view and keep it in the
    // application-level undo history of its editor (if that file is open).
    bool removeBreakpointFromTable(int index, bool forProject);
    // Remove all the breakpoints shown in the table as one undoable action.
    void removeAllBreakpointsFromTable(bool forProject);
    // Undo/redo of the breakpoints removed from the breakpoint table while their
    // file has no open editor. There is no Editor to hold the command, so they
    // use the null key of the same history.
    bool canUndoUnboundBreakpoint() const;
    bool canRedoUnboundBreakpoint() const;
    bool lastBreakpointActionWasUnbound() const;
    bool undoUnboundBreakpoint();
    bool redoUnboundBreakpoint();
    // Drop the application-level breakpoint histories (project switch, clear all).
    void clearBreakpointHistories();

    bool debuggerReadyForEvalTip();
    bool requestEvalTip(Editor *e, const QString& s);
    void onEditorTipEvalValueReady(Editor *e);

    void beginUpdate();
    void endUpdate();
    void applySettings();
    void applyColorSchemes(const QString& name);
    bool isFileOpened(const QString& fullfilepath) const;
    bool hasFilename(const QString& filename) const;
    int pageCount() const;
    void selectNextPage();
    void selectPreviousPage();
    void showActiveEditorCaret();

    Editor* operator[](int index);

    QTabWidget *leftPageWidget() const;

    QTabWidget *rightPageWidget() const;

    PCppParser sharedParser(ParserLanguage language, const QTabWidget *widget);
    void refreshNonProjectParsers();

    PCppParser createParserForEditor(Editor *editor);
    void updateParserForEditor(Editor *editor);

    std::unique_ptr<BaseReformatter> createReformatterForEditor(Editor *);

    using AutoSaveCondition = std::function<bool()>;
    using AutoSaveClock = std::function<QDateTime()>;
    void resetAutoSaveTimer();
    void setAutoSaveEnvironment(EditorSettings *settings,
                                AutoSaveCondition allowed,
                                AutoSaveCondition hasProject,
                                AutoSaveClock now);

signals:
    void editorClosed();
    void editorOpenned();
    void autoSaveFinished(int count);
    void autoSaveError(Editor *editor, const QString &filename, const QString &reason);
private:
    void doAutoSave(Editor *editor);
    PCppParser sharedParser(QHash<ParserLanguage,std::weak_ptr<CppParser>> & sharedParsers, ParserLanguage language);

    QTabWidget* getNewEditorPageControl() const;
    QTabWidget* getFocusedPageControl() const;
    void showLayout(LayoutShowType layout);
    bool saveEditorForClose(Editor *editor, bool force);
    void reparseEditor(Editor *editor);
    void doRemoveEditor(Editor* e);
    // Queues one breakpoint refresh for the next event loop iteration:
    // callers may run inside QTabWidget::removeTab() (a page show event), where the
    // tab widget is inconsistent and a page can be a null pointer.
    void requestUpdateEditorBreakpoints();
    // breakpoint/bookmark/caret-list shifting must run only once per shared
    // document: exactly one view of a peer pair is connected to the
    // structural-change signals (linesInserted/linesDeleted/lineMoved)
    void connectStructuralSignals(Editor *e);
    void disconnectStructuralSignals(Editor *e);
#ifdef ENABLE_SDCC
    CompilerType getCompilerTypeForEditor(const Editor *e) const;
#endif
private slots:
    void updateEditorTabCaption(Editor* e);
    void onBreakpointAdded(const Editor* e, int line, const QString& fingerprint);
    void onBreakpointRemoved(const Editor* e, int line);
    void onBreakpointsCleared(const Editor* e);
    void onEditorShown(Editor *e);
    void onFileSaving(Editor *e, const QString& filename);
    void onFileSaved(Editor *e, const QString& filename);
    void onFileRenamed(Editor *e, const QString &oldFilename, const QString &newFilename);
    void onFileSaveAsed(Editor *e, const QString &oldFilename, const QString &newFilename);
    void onFileSaveError(Editor *e, const QString& filename, const QString& reason);
    void onEditorLinesInserted(int startLine, int count);
    void onEditorLinesRemoved(int startLine, int count);
    void onEditorLineMoved(int fromLine, int toLine);
    void onEditorLinesMerged(int removedLine, int intoLine);
    void onEditorLinesSplit(int mergedLine, int newLine);
    void onEditorStatusChanged(QSynedit::StatusChanges changes);
    void onEditorFontSizeChangedByWheel(int newSize);
    void onEditorFileEncodingChanged(Editor *e);
    void onEditorEncodingChanged(Editor *e);
    void onEditorFileTypeChanged(Editor *e);
    void onAutoSaveTimeout();
private:
    friend class TestEditorManagerAutoSave;
    friend class TestEditorManagerReparse;
    LayoutShowType mLayout;
    QTabWidget *mLeftPageWidget;
    QTabWidget *mRightPageWidget;
    QSplitter *mSplitter;
    QWidget *mPanel;
    int mUpdateCount;
    QHash<Editor *, bool> mSavedAutoReparseStates;
    QHash<const QSynedit::Document*, QPointer<Editor>> mStructuralWired;
    QHash<ParserLanguage,std::weak_ptr<CppParser>> mSharedParsers;
    QHash<ParserLanguage,std::weak_ptr<CppParser>> mSharedParsersForRight;
    QHash<ParserLanguage,std::weak_ptr<CppParser>> mSharedParsersForLeft;
    mutable QRecursiveMutex mMutex;
    QTimer mAutoSaveTimer;
    EditorSettings *mAutoSaveSettings;
    AutoSaveCondition mAutoSaveAllowed;
    AutoSaveCondition mAutoSaveHasProject;
    AutoSaveClock mAutoSaveNow;
};

#endif // EDITORLIST_H
