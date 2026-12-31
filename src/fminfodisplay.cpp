/*
    SPDX-FileCopyrightText: 2009 Pierre Marchand <pierremarc@oep-h.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "fminfodisplay.h"

#include "fmencdata.h"
#include "fmfontdb.h"
#include "fmfontstrings.h"
#include "fmlicense.h"
#include "fontitem.h"
#include "typotek.h"

#include <KLocalizedString>
#include <QMap>
#include <QObject>
#include <QRegularExpression>
#include <QStringList>

#include <QBuffer>
#include <QByteArray>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QRectF>
#include <QTransform>
#include <QtMath>

FMInfoDisplay::FMInfoDisplay(FontItem *font, const QColor &headlineColor, const QColor &labelColor)
    : labelColor(labelColor.name())
{
    // What shows the page is a QTextBrowser, or the browser of who reads an
    // exported index: tables and a few attributes, no style sheet.
    html = "<html>\n<head>\n";
    html += "<title>" + xhtmlifies(font->fancyName()) + "</title>\n";
    html += "<meta http-equiv=\"Content-Type\" content=\"text/html; charset=UTF-8\" />\n";
    html += "</head>\n<body>\n";
    html += writePreview(font, headlineColor);
    html += writeOrderedInfo(font);
    html += "</body>\n </html>\n";

#ifdef BUILD_TYPE_DEBUG
    QFile df("fontmatrix.xhtml");
    if (df.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        df.write(html.toUtf8());
    }
#endif
}

FMInfoDisplay::~FMInfoDisplay() = default;

QString FMInfoDisplay::getHtml()
{
    return html;
}

QString FMInfoDisplay::group(const QString &title, const QString &rows)
{
    if (rows.isEmpty())
        return QString();
    return "<h3>" + xhtmlifies(title) + "</h3>\n<table class=\"infoblock\" width=\"100%\" cellspacing=\"0\" cellpadding=\"3\">\n" + rows + "</table>\n";
}

QString FMInfoDisplay::row(const QString &label, const QString &value)
{
    if (value.isEmpty())
        return QString();
    // one arg() call each: a path or a name may hold a "%2" of its own
    return QString("<tr><td class=\"infoname\" width=\"28%\" valign=\"top\" style=\"color:%1\">").arg(labelColor) + xhtmlifies(label)
        + "</td><td valign=\"top\">" + value + "</td></tr>\n";
}

QString FMInfoDisplay::writeFsType(FontItem *font)
{
    const FontItem::FsType OSFsType(font->getFsType());
    QStringList flags;
    const auto flag = [&flags](FontItem::FsType f) {
        flags << "<b>" + FontStrings::FsType(f, true) + "</b> — " + FontStrings::FsType(f, false);
    };
    // 0 - 3 are exclusive
    if (OSFsType == FontItem::NOT_RESTRICTED)
        flag(FontItem::NOT_RESTRICTED);
    else if (OSFsType & FontItem::RESTRICTED)
        flag(FontItem::RESTRICTED);
    else if (OSFsType & FontItem::PREVIEW_PRINT)
        flag(FontItem::PREVIEW_PRINT);
    else if (OSFsType & FontItem::EDIT_EMBED)
        flag(FontItem::EDIT_EMBED);
    if (OSFsType & FontItem::NOSUBSET)
        flag(FontItem::NOSUBSET);
    if (OSFsType & FontItem::BITMAP_ONLY)
        flag(FontItem::BITMAP_ONLY);
    return row(i18nc("@label what the font allows of embedding it in a document", "Embedding"), flags.join("<br/>"));
}

QString FMInfoDisplay::writeVariations(FontItem *font)
{
    if (!font->isVariable())
        return QString();
    QStringList axisLines;
    const QList<FontVariationAxis> axes(font->variationAxes());
    for (const FontVariationAxis &axis : axes) {
        axisLines << xhtmlifies(i18nc("@item an axis of a variable font: %1 name, %2 tag, %3 minimum, %4 maximum, %5 default",
                                      "%1 (%2): from %3 to %4, %5 by default",
                                      axis.name,
                                      axis.tag,
                                      QString::number(axis.minimum),
                                      QString::number(axis.maximum),
                                      QString::number(axis.def)));
    }
    QStringList instanceNames;
    const QList<FontNamedInstance> instances(font->namedInstances());
    for (const FontNamedInstance &instance : instances)
        instanceNames << xhtmlifies(instance.name);
    return row(i18nc("@title:group the axes of a variable font", "Variation Axes"), axisLines.join("<br/>"))
        + row(i18nc("@title:group the named instances of a variable font", "Named Instances"), instanceNames.join(", "));
}

QString FMInfoDisplay::writeLangOS2(FontItem *font)
{
    return row(i18nc("@title:group", "Unicode Ranges"), font->supportedLangDeclaration().join(", "));
}

QString FMInfoDisplay::writePreview(FontItem *font, const QColor &color)
{
    // The name of the font, set in the font: an image, since QTextBrowser
    // resolves <img src=data:...> but knows nothing of the font. It is drawn
    // in the colour of the text around it; black would vanish on a dark
    // colour scheme.
    QList<QPainterPath> glyphs;
    QTransform tf;
    double pifs(typotek::getInstance()->getPreviewInfoFontSize());
    double scaleFactor(pifs / font->getUnitPerEm());
    QRectF bounds;
    double vertOffset(pifs);
    double horOffset(0);
    tf.translate(horOffset, vertOffset);

    for (const auto fancyNameList = font->fancyName(); const auto &c : fancyNameList) {
        QGraphicsPathItem *gpi(font->itemFromChar(c.unicode(), pifs));
        if (gpi) {
            const QPainterPath glyph(tf.map(gpi->path()));
            glyphs << glyph;
            horOffset += gpi->data(GLYPH_DATA_HADVANCE).toDouble() * scaleFactor;
            bounds |= glyph.boundingRect();
            tf.translate(gpi->data(GLYPH_DATA_HADVANCE).toDouble() * scaleFactor, 0);
            delete gpi;
        }
    }

    // As large as what was drawn: the baseline is one font size down, and
    // neither that nor the tallest glyph says where the descenders end.
    const int w = qCeil(qMax(horOffset, bounds.right())) + 1;
    const double above = qMax(0.0, -bounds.top()); // a glyph taller than the font size
    const int h = qCeil(bounds.bottom() + above) + 1;
    if (glyphs.isEmpty() || bounds.isEmpty() || w <= 1 || h <= 1)
        return QString();

    QImage image(w, h, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(0, above);
        for (const QPainterPath &glyph : std::as_const(glyphs))
            painter.fillPath(glyph, color);
    }

    QByteArray pngBytes;
    QBuffer buffer(&pngBytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");

    return QStringLiteral("<div id=\"previewblock\"><img src=\"data:image/png;base64,%1\"/></div>\n").arg(QString::fromLatin1(pngBytes.toBase64()));
}

QString FMInfoDisplay::writeOrderedInfo(FontItem *font)
{
    // The name table, one value per field: the first record that has it.
    QMap<int, QString> names;
    const FontInfoMap moreInfo(FMFontDb::DB()->getInfoMap(font->path()));
    for (auto lit = moreInfo.constBegin(); lit != moreInfo.constEnd(); ++lit) {
        for (auto mit = lit.value().constBegin(); mit != lit.value().constEnd(); ++mit) {
            if (names.contains(mit.key()))
                continue;
            QString value(url2href(xhtmlifies(mit.value())));
            value.replace("\n", "<br/>");
            names.insert(mit.key(), value);
        }
    }
    const QMap<FMFontDb::InfoItem, QString> fieldNames(FontStrings::Names());
    const auto fields = [&](const QList<FMFontDb::InfoItem> &order) {
        QString rows;
        for (const FMFontDb::InfoItem field : order)
            rows += row(fieldNames.value(field), names.value(field));
        return rows;
    };

    QString ret;
    ret += group(i18nc("@title:group what a font is called and who made it", "Names"),
                 fields({FMFontDb::FontFamily,
                         FMFontDb::FontSubfamily,
                         FMFontDb::FullFontName,
                         FMFontDb::PostscriptName,
                         FMFontDb::PreferredFamily,
                         FMFontDb::PreferredSubfamily,
                         FMFontDb::CompatibleMacintosh,
                         FMFontDb::PostScriptCIDName,
                         FMFontDb::VersionString,
                         FMFontDb::UniqueFontIdentifier,
                         FMFontDb::Designer,
                         FMFontDb::ManufacturerName,
                         FMFontDb::Description,
                         FMFontDb::SampleText}));

    // what the licence fields of the name table say, in one word, before the fields
    ret += group(
        i18nc("@title:group the licence and the rights of a font", "Legal"),
        row(i18nc("@label the licence of a font, recognised from its wording", "License"), xhtmlifies(FMLicense::name(FMLicense::of(font))))
            + fields(
                {FMFontDb::LicenseDescription, FMFontDb::LicenseInfoURL, FMFontDb::Copyright, FMFontDb::Trademark, FMFontDb::URLVendor, FMFontDb::URLDesigner})
            + writeFsType(font));

    QString fontType(font->type());
    if (fontType == QString("CFF"))
        fontType = QString("OpenType");
    QString technical;
    technical += row(i18nc("@label", "File"), xhtmlifies(font->path()).replace("/", "/&shy;"));
    technical += row(i18nc("@label", "Font Type"), xhtmlifies(fontType));
    technical += row(i18nc("@label", "Glyphs count"), QString::number(font->glyphsCount()));
    if (font->hasColor()) {
        // CBDT and sbix hold bitmaps, COLR layers of outlines with the colours of CPAL, SVG documents
        technical += row(i18nc("@label the tables a colour font has its colours in", "Color"), font->colorTables().join(QLatin1String(", ")));
    }
    technical += row(i18nc("@title:group", "Charmaps List"), font->charmaps().join(", "));
    technical += writeVariations(font);
    technical += writeLangOS2(font);
    ret += group(i18nc("@title:group what the file of a font holds", "Technical"), technical);

    ret += writePanose(font);
    return ret;
}

QString FMInfoDisplay::writePanose(FontItem *font)
{
    QString rows;
    const QString pN(FMFontDb::DB()->getValue(font->path(), FMFontDb::Panose, false).toString());
    const QStringList pl(pN.split(":"));
    if (pl.count() == 10) {
        const auto panoseKeys(FontStrings::Panose().keys());
        for (int i(0); i < panoseKeys.count(); ++i) {
            const FontStrings::PanoseKey k(panoseKeys.at(i));
            rows += row(FontStrings::PanoseKeyName(k), FontStrings::Panose().value(k).value(pl[i].toInt()));
        }
    }
    return group(QStringLiteral("Panose"), rows);
}

/**
 * Make HTTP links out of url in a text string
 */
QString FMInfoDisplay::url2href(QString value)
{
    static const QString punctuationAfter = "\\.\\,;:!?)\"'";
    static const QRegularExpression rxWww("([^/])(www\\.[\\w\\d])");
    static const QRegularExpression rx("(http[s]?://\\S+?)([" + punctuationAfter + "](?:\\s|$))"); // non-greedy
    static const QRegularExpression rxLink("(http[s]?://\\S+)[\\.]?");
    static const QRegularExpression rxSpace("(</a>)\\s([" + punctuationAfter + "])");
    value.replace(rxWww, "\\1http://\\2"); // add an http to www. without it
    value.replace(rx, "\\1 \\2"); // add a space before  punctuation "attached" to url
    value.replace(rx, "\\1 \\2"); // run the prepared regexp twice for ")."
    value.replace(rxLink, "<a href=\"\\1\">\\1</a>"); // Make HTTP links
    value.replace(rxSpace, "\\1\\2"); // remove extra space after </a>
    return value;
} // url2href

QString FMInfoDisplay::xhtmlifies(const QString &value)
{
    QMap<int, QString> pattern;
    pattern[0x22] = "&#34;"; // "
    pattern[0x26] = "&#38;"; // &
    pattern[0x27] = "&#39;"; // '
    pattern[0x3c] = "&#60;"; // <
    pattern[0x3e] = "&#62;"; // >

    QString ret;
    int len(value.length());
    for (int i(0); i < len; ++i) {
        if (pattern.contains(value[i].unicode())) {
            ret += pattern[value[i].unicode()];
        } else
            ret += value[i];
    }
    return ret;
}
