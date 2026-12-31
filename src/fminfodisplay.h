/*
    SPDX-FileCopyrightText: 2009 Pierre Marchand <pierremarc@oep-h.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef FMINFODISPLAY_H
#define FMINFODISPLAY_H

#include <QColor>
#include <QString>

/**
A processing class generating XHTML to be displayed in Info tab.

    @author Pierre Marchand <pierremarc@oep-h.com>
*/

class FontItem;
class FMInfoDisplay
{
    FMInfoDisplay() = default;
    QString html;

    QString labelColor; ///< the colour of the left column, as CSS

    QString writePreview(FontItem *font, const QColor &color);
    /// the three groups of the page: names, legal, technical
    QString writeOrderedInfo(FontItem *font);
    /// rows of the technical group
    QString writeFsType(FontItem *font);
    QString writeVariations(FontItem *font);
    QString writeLangOS2(FontItem *font);
    QString writePanose(FontItem *font);

    /// a group of the page: its title over a table of rows
    QString group(const QString &title, const QString &rows);
    /// a row of a group; @p value is HTML already
    QString row(const QString &label, const QString &value);

    QString url2href(QString value);
    QString xhtmlifies(const QString &value);

public:
    /**
     * @p headlineColor is the colour of the name of the font at the top, which is an image:
     * the text colour of the widget that shows the page. Black is for a page of its own.
     * @p labelColor is the quieter colour of the left column.
     */
    explicit FMInfoDisplay(FontItem *font, const QColor &headlineColor = Qt::black, const QColor &labelColor = Qt::darkGray);
    ~FMInfoDisplay();

    QString getHtml();
};

#endif
