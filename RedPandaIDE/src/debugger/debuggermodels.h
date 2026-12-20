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
#ifndef DEBUGGER_MODELS_H
#define DEBUGGER_MODELS_H

#include <QAbstractTableModel>
#include <QList>
#include <QList>
#include <QMap>
#include <QMutex>
#include <QObject>
#include <QProcess>
#include <QQueue>
#include <QQueue>
#include <QSemaphore>
#include <QSet>
#include <QThread>
#include <QTimer>
#include <memory>
#include "gdbmiresultparser.h"

struct WatchVar;
using  PWatchVar = std::shared_ptr<WatchVar>;
struct WatchVar {
    QString name;
    QString expression;
    bool hasMore;
    QString value;
    QString type;
    int numChild;
    QList<PWatchVar> children;
    std::weak_ptr<WatchVar> parent; //use raw point to prevent circular-reference
    qint64 timestamp;
};

enum class BreakpointType {
    Breakpoint,
    Watchpoint,
    ReadWatchpoint,
    WriteWatchpoint
};

struct Breakpoint {
    int number; // breakpoint number
    QString type; // type of the breakpoint
    QString catch_type;
    int line;
    QString filename;
    QString condition;
    bool enabled;
    BreakpointType breakpointType;
    qint64 timestamp;
    // The code the breakpoint was set on, as normalized text (see
    // breakpointContextFingerprint()): the line itself plus its neighbours, so
    // that repeated lines can be told apart. It lets the breakpoint follow its
    // code when the file changes (reloaded from the disk, reformatted, or
    // restored from an older session); it's empty for breakpoints loaded from a
    // config file written before this field existed.
    QString fingerprint;
};

using PBreakpoint = std::shared_ptr<Breakpoint>;

// Normalized text of a source line: whitespace is removed (reformatting mostly
// changes the indentation and the spacing between tokens) and the result is
// capped, so that a very long line doesn't bloat the session file.
// (Inline: it is used by the editor, which is also built without the debugger
// sources, in the tests.)
inline QString breakpointFingerprint(const QString& lineText)
{
    // a longer line keeps only its first characters: the session file must stay
    // small, and a prefix is specific enough to tell code apart
    const int maxLength = 200;
    QString result;
    // lineText.length() is int in Qt5 and qsizetype in Qt6
    result.reserve(qMin(static_cast<int>(lineText.length()), maxLength));
    foreach (QChar ch, lineText) {
        if (ch.isSpace())
            continue;
        result.append(ch);
        if (result.length()>=maxLength)
            break;
    }
    return result;
}

// Anchor of a breakpoint: the fingerprints of the line it is set on and of its
// neighbours, joined by '\n'. The neighbours tell repeated code lines (many
// "return 0;") apart; pass an empty string for a line that doesn't exist (the
// first and the last line of the file). Normalized text never contains
// whitespace, so the '\n' separator is unambiguous - and a fingerprint without
// any '\n' is a plain line fingerprint, as written by older versions.
inline QString breakpointContextFingerprint(const QString& previousLine,
                                            const QString& line,
                                            const QString& nextLine)
{
    return breakpointFingerprint(previousLine) + QLatin1Char('\n')
            + breakpointFingerprint(line) + QLatin1Char('\n')
            + breakpointFingerprint(nextLine);
}

struct Trace {
    QString funcname;
    QString filename;
    QString address;
    int line;
    int level;
};

using PTrace = std::shared_ptr<Trace>;

class RegisterModel: public QAbstractTableModel {
    Q_OBJECT
public:
    explicit RegisterModel(QObject* parent = nullptr);
    int rowCount(const QModelIndex &parent) const override;
    int columnCount(const QModelIndex &parent) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    void updateNames(const QStringList& regNames);
    void updateValues(const QHash<int,QString> registerValues);
    void clear();
private:
    QHash<QString,QString> mRegisterDescriptions;
    QStringList mRegisterNames;
    QHash<int,int> mRegisterNameIndex;
    QHash<int,QString> mRegisterValues;
};

class Debugger;

class BreakpointModel: public QAbstractTableModel {
    Q_OBJECT
    // QAbstractItemModel interface
public:
    explicit BreakpointModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent) const override;
    int columnCount(const QModelIndex &parent) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    void addBreakpoint(PBreakpoint p, bool forProject);
    void clear(bool forProject);
    void removeBreakpoint(int index, bool forProject);
    void removeBreakpointsInFile(const QString& fileName, bool forProject);
    void renameBreakpointFilenames(const QString& oldFileName,const QString& newFileName, bool forProject);
    // Puts the breakpoints of a file back on the code they were set on, using
    // their fingerprint: a breakpoint whose line doesn't hold its code any more
    // is moved to the nearest line that does - looking first for the whole
    // context (the line and its neighbours), then for the line text alone.
    // Content is the current content of the file. Breakpoints whose code can't be
    // found keep their line and their fingerprint - they are never dropped, and
    // that fingerprint is the memory of the code they were set on: the content can
    // hold it again, for one by undoing the merge of its line with the line above,
    // and the breakpoint then follows it. Breakpoints that don't have a
    // fingerprint yet store the one of the line they are on, so that they can
    // be re-anchored from now on (also for config files written by older
    // versions).
    void reanchorBreakpoints(const QString& filename, const QStringList& content, bool forProject,
                             bool keepRemovedHistory = false);
    // Remove breakpoints of a file reloaded from disk whose anchored code no
    // longer exists; otherwise an identical numeric line would inherit them.
    void removeUnanchoredBreakpoints(const QString& filename, const QStringList& content,
                                     bool forProject);
    // Moving the breakpoints stored on an empty line (from an old config, for
    // instance) to the nearest line that can hold a breakpoint, and refreshing
    // their anchors.  Called when an editor shows the file.
    void snapBreakpointsToCode(const QString& filename, const QStringList& content, bool forProject);
    PBreakpoint setBreakPointCondition(int index, const QString& condition, bool forProject);
    PBreakpoint setBreakpointEnabled(int index, bool enabled, bool forProject);
    const QList<PBreakpoint>& breakpoints(bool forProject) const {
        return forProject?mProjectBreakpoints:mBreakpoints;
    }

    PBreakpoint breakpoint(int index, bool forProject) const;

signals:
    void breakpointConditionEdited(int index, bool forProject);
    void breakpointEnabledEdited(int index, bool forProject);

public slots:
    void updateBreakpointNumber(const QString& filename, int line, int number, const QString& condition = QString());
    void invalidateAllBreakpointNumbers(); // call this when gdb is stopped
    void onFileDeleteLines(const QString& filename, int startLine, int count, bool forProject,
                           bool undoRedo = false);
    // undoRedo tells whether the insertion is the undo/redo of a line deletion:
    // only then are the breakpoints that deletion removed put back (see
    // onFileDeleteLines()). A plain insertion of a line at the same place must not
    // bring back a breakpoint the user removed by deleting its line.
    void onFileInsertLines(const QString& filename, int startLine, int count,
                           bool forProject, bool undoRedo = false);
    void onFileLineMoved(const QString& filename, int fromLine, int toLine, bool forProject,
                         bool keepRemovedHistory = false);
    void onFileMergeLines(const QString& filename, int removedLine, int intoLine, bool forProject,
                          bool keepRemovedHistory = false);
private:
    bool isForProject() const;
    void setIsForProject(bool newIsForProject);
    QList<PBreakpoint> loadJson(const QJsonArray& jsonArray, qint64 criteriaTime);
    QJsonArray toJson(const QString& projectFolder);
    void setBreakpoints(const QList<PBreakpoint>& list, bool forProject);

private:
    // What a line deletion removed: the breakpoints of the deleted lines are kept
    // until the next line insertion. If that insertion is the undo of the deletion,
    // they are put back on their original lines; any other edit drops them.
    struct RemovedBreakpoint {
        int line = 0;
        bool forProject = false;
        QList<PBreakpoint> breakpoints;
    };
    QMap<QString, QList<RemovedBreakpoint>> mRemovedBreakpoints;
    void clearRemovedBreakpoints(const QString& filename, bool forProject);
    void removeBreakpointFromRemovedHistory(const PBreakpoint& breakpoint, bool forProject);
    void clearRemovedBreakpointsForModel(bool forProject);

    QList<PBreakpoint> mBreakpoints;
    QList<PBreakpoint> mProjectBreakpoints;
    bool mIsForProject;

    friend class Debugger;
};

class BacktraceModel : public QAbstractTableModel {
    Q_OBJECT
    // QAbstractItemModel interface
public:
    explicit BacktraceModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent) const override;
    int columnCount(const QModelIndex &parent) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    void setTraces(QList<PTrace> traces);
    void clear();
    const QList<PTrace>& backtraces() const;
    PTrace backtrace(int index) const;
private:
    QList<PTrace> mList;
};

class WatchModel: public QAbstractItemModel {
    Q_OBJECT
public:
    explicit WatchModel(QObject *parent = nullptr);
    QVariant data(const QModelIndex &index, int role) const override;

    QModelIndex index(int row, int column,
                      const QModelIndex &parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex &index) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    void fetchMore(const QModelIndex &parent) override;
    bool canFetchMore(const QModelIndex &parent) const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    bool hasChildren(const QModelIndex &parent) const override;
    QModelIndex index(PWatchVar var) const;
    QModelIndex index(WatchVar* pVar) const;

    void removeWatchVar(const QString& expression);
    void removeWatchVar(const QModelIndex& index);
    void clear();
    void clear(bool forProject);
    PWatchVar findWatchVar(const QModelIndex& index);
    PWatchVar findWatchVar(const QString& expr);
    void resetAllVarInfos();
    void clearAllVarInfos();
    void beginUpdate();
    void endUpdate();
    void notifyUpdated(PWatchVar var);
signals:
    void setWatchVarValue(const QString& name, const QString& value);
public  slots:
    void updateVarInfo(const QString& expression,
                    const QString& name,
                    int numChild,
                    const QString& value,
                    const QString& type,
                    bool hasMore);
    void prepareVarChildren(const QString& parentName, int numChild, bool hasMore);
    void addVarChild(const QString& parentName, const QString& name,
                     const QString& exp, int numChild,
                     const QString& value, const QString& type,
                     bool hasMore);
    void updateVarValue(const QString& name, const QString& val,
                         const QString& inScope, bool typeChanged,
                         const QString& newType, int newNumChildren,
                         bool hasMore);
    void updateAllHasMoreVars();
signals:
    void fetchChildren(const QString& name);
private:
    bool isForProject() const;
    void setIsForProject(bool newIsForProject);
    const QList<PWatchVar> &watchVars(bool forProject) const;
    QJsonArray toJson(bool forProject);
    QList<PWatchVar> loadJson(const QJsonArray &jsonArray, qint64 criteriaTimestamp);
    const QList<PWatchVar> &watchVars() const;
    void addWatchVar(PWatchVar watchVar, bool forProject);
    void setWatchVars(const QList<PWatchVar> list, bool forProject);

private:
    QList<PWatchVar> mWatchVars;
    QList<PWatchVar> mProjectWatchVars;

    QHash<QString,PWatchVar> mVarIndex; //var index is only valid for the current debugging session

    int mUpdateCount;
    bool mIsForProject;

    // QAbstractItemModel interface
public:
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;

    friend class Debugger;
};

struct MemoryLine {
    uintptr_t startAddress;
    QList<unsigned char> datas;
    QSet<int> changedDatas;
};

using PMemoryLine = std::shared_ptr<MemoryLine>;

class MemoryModel: public QAbstractTableModel{
    Q_OBJECT
public:
    explicit MemoryModel(int dataPerLine,QObject* parent=nullptr);

    void updateMemory(const QStringList& value);
    qulonglong startAddress() const;
    void reset();
    // QAbstractItemModel interface
signals:
    void setMemoryData(qlonglong address, unsigned char data);
public:
    int rowCount(const QModelIndex &parent) const override;
    int columnCount(const QModelIndex &parent) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;

private:
    int mDataPerLine;
    QList<PMemoryLine> mLines;
    qulonglong mStartAddress;
};

#endif // DEBUGGER_MODELS_H
