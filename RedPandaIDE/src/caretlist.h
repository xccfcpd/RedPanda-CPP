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
#ifndef CARETLIST_H
#define CARETLIST_H
#include <QString>
#include <memory>
#include <QVector>
#include <QObject>
#include <QMap>
#include <QList>
#include <QPointer>

class Editor;

struct EditorCaret{
    QPointer<Editor> editor;
    int line;
    int aChar;
};
using PEditorCaret = std::unique_ptr<EditorCaret>;

class CaretList:public QObject
{
    Q_OBJECT
public:
    explicit CaretList(QObject* parent = nullptr);
public:
    void addCaret(Editor *editor, int line, int aChar);
    bool hasPrevious() const;
    bool hasNext() const;
    const PEditorCaret &gotoAndGetPrevious();
    const PEditorCaret &gotoAndGetNext();
    void removeEditor(const Editor* editor);
    // Puts the carets of a file back on their code after the whole content of its
    // editor has been replaced: "lineMap" maps the lines of the old content to the
    // lines of the new one (see Editor::replaceContentAndRemap()). The incremental
    // line bookkeeping (onLinesDeleted() and the others) is skipped while that
    // replacement runs, so this is the only place that moves them.
    void remapLines(const Editor* editor, const QMap<int,int>& lineMap);
    // The distinct lines the carets of the given file are on: the editor anchors
    // them when it replaces the whole content, so that the history entries are
    // moved too and not left on stale lines (see remapLines()). Distinct lines,
    // because the history can get long.
    QList<int> caretLines(const Editor* editor) const;
    void reset();
    void pause();
    void unPause();
public slots:
    void onLinesDeleted(const Editor* editor, int firstLine, int count);
    void onLinesInserted(const Editor* editor, int firstLine, int count);
    void onLinesMoved(const Editor* editor, int fromLine, int toLine);
    // A merge appends the text of the removed line to the line above it: the carets
    // of the removed line follow their code there, and come back on their own line
    // when the merge is undone (see onLinesSplit()).
    void onLinesMerged(const Editor* editor, int removedLine, int intoLine);
    void onLinesSplit(const Editor* editor, int mergedLine, int newLine);
private:
    void removeCaret(int index);
    void forgetCaret(const EditorCaret* caret);
private:
    struct MergedCarets {
        int removedLine = 0;
        // Raw pointers: the entries live in mList, and forgetCaret() drops them
        // from these records when their entry is removed.
        QList<EditorCaret*> carets;
    };
    std::vector<PEditorCaret> mList;
    // The carets a merge moved, per editor (innermost last), so that undoing the
    // merge puts them back on the line they were set on.
    QMap<const Editor*, QList<MergedCarets>> mMergedCarets;
    int mIndex;
    bool mPauseAdd;
    static const PEditorCaret NullCaret;
};

#endif // CARETLIST_H
