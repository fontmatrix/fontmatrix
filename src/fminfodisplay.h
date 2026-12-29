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

    QString writeFsType(FontItem *font);
    QString writePreview(FontItem *font, const QColor &color);
    QString writeOrderedInfo(FontItem *font);
    QString writePanose(FontItem *font);
    QString writeLangOS2(FontItem *font);
    QString writeVariations(FontItem *font);

    QString url2href(QString value);
    QString xhtmlifies(const QString &value);

public:
    /**
     * @p headlineColor is the colour of the name of the font at the top, which is an image:
     * the text colour of the widget that shows the page. Black is for a page of its own.
     */
    explicit FMInfoDisplay(FontItem *font, const QColor &headlineColor = Qt::black);
    ~FMInfoDisplay();

    QString getHtml();
};

#endif
