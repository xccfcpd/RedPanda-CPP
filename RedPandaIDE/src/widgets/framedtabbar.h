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
#ifndef FRAMEDTABBAR_H
#define FRAMEDTABBAR_H

#include <QColor>
#include <QPainter>
#include <QTabBar>
#include <QTabWidget>

// In document mode Fusion leaves the selected tab open at the bottom.
// ClosedTabBar closes that side of the tab outline so that the bottom border
// of the tab row is continuous, while keeping the native rendering of tabs.
class ClosedTabBar : public QTabBar
{
public:
    explicit ClosedTabBar(QWidget *parent = nullptr) : QTabBar(parent) {}

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QTabBar::paintEvent(event);
        const int index = currentIndex();
        if (index < 0 || index >= count())
            return;
        const QRect tab = tabRect(index);
        if (tab.isEmpty())
            return;
        QPainter painter(this);
        const QColor border = palette().color(isEnabled() ? QPalette::Active
                                                         : QPalette::Disabled,
                                              QPalette::Mid);
        painter.setPen(border);
        // The native outline is painted just inside the tab rectangle; one
        // logical pixel above bottom() meets the outline of the other tabs.
        painter.drawLine(tab.left() + 1, tab.bottom() - 1,
                         tab.right() - 1, tab.bottom() - 1);
        // Below the tab outline Fusion leaves a short gap before the left
        // border of the pane starts.  Continue that border down to the pane.
        painter.drawLine(0, tab.bottom(), 0, height() - 1);
    }
};

class ClosedTabWidget : public QTabWidget
{
public:
    explicit ClosedTabWidget(QWidget *parent = nullptr) : QTabWidget(parent)
    {
        setTabBar(new ClosedTabBar(this));
    }
};

#endif // FRAMEDTABBAR_H
