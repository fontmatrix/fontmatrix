/*
    SPDX-FileCopyrightText: 2007 Pierre Marchand <pierre@oep-h.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "fmpreviewlist.h"
#include "fontmatrix_debug.h"

#include "fmactivate.h"
#include "fmactivationreport.h"
#include "fmfloatingpreview.h"
#include "fmfontdb.h"
#include "fontitem.h"
#include "mainviewwidget.h"
#include "typotek.h"

#include "fmconfig.h"
#include <KLocalizedString>
#include <QDebug>
#include <QImage>
#include <QScrollBar>
// #include <QDrag>
// #include <QMimeData>
#include <QApplication>
#include <QBrush>
#include <QFontDatabase>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QStyle>
#include <QWheelEvent>

constexpr int FM_MINIMUM_PREVIEW_WIDTH = 280;

/// the margin around a tile, and the room left and right of the name under the preview
constexpr int FM_TILE_MARGIN = 3;
constexpr int FM_TILE_PADDING = 8;

QVector<QRgb> FMPreviewIconEngine::m_selPalette;
QRgb FMPreviewIconEngine::m_selFrom = 0;
QRgb FMPreviewIconEngine::m_selTo = 0;

FMPreviewIconEngine::FMPreviewIconEngine() = default;

void FMPreviewIconEngine::ensureSelPalette()
{
    // the ramp from the selection colour to the colour of selected text: made again when
    // the colour scheme changes, which it can while the program runs
    const QColor sColor(QApplication::palette().color(QPalette::Highlight));
    const QColor tColor(QApplication::palette().color(QPalette::HighlightedText));
    if (!m_selPalette.isEmpty() && sColor.rgb() == m_selFrom && tColor.rgb() == m_selTo)
        return;
    m_selFrom = sColor.rgb();
    m_selTo = tColor.rgb();
    m_selPalette.clear();
    constexpr int cpal = 256;
    for (int aa = 0; aa < cpal; ++aa) {
        const int sn(cpal - aa);
        const int tn(aa);
        m_selPalette << qRgb(((sColor.red() * sn) + (tColor.red() * tn)) / cpal,
                             ((sColor.green() * sn) + (tColor.green() * tn)) / cpal,
                             ((sColor.blue() * sn) + (tColor.blue() * tn)) / cpal);
    }
}

QIconEngine *FMPreviewIconEngine::clone() const
{
    // QIcon calls this when a shared icon is modified; a null engine crashes it
    return new FMPreviewIconEngine(*this);
}

QVector<QRgb> FMPreviewIconEngine::actualSelPalette(const QVector<QRgb> &orig)
{
    ensureSelPalette();
    QRgb r(QApplication::palette().color(QPalette::Highlight).rgb());
    QVector<QRgb> ret;
    for (int i(0); i < 256; ++i)
        ret << r;
    QColor bgColor(QApplication::palette().color(QPalette::Base));
    QColor fgColor(QApplication::palette().color(QPalette::Text));

    // In m_selPalette, background is at the begining of the vector

    bool DarkOnLight(fgColor.rgb() < bgColor.rgb());
    // order is dark first, light last
    QMap<QRgb, int> order;
    for (int i(0); i < orig.size(); ++i)
        order[orig[i]] = i;
    QList<int> oIdx(order.values());
    if (DarkOnLight) {
        // oIdx has background values at the end
        int v(0);
        for (int c(oIdx.size() - 1); c >= 0; --c) {
            ret[oIdx[c]] = m_selPalette.at(v);
            ++v;
        }
    } else {
        int v(0);
        for (int c(0); c < oIdx.size(); c++) {
            ret[oIdx[c]] = m_selPalette.at(v);
            ++v;
        }
    }
    return ret;
}

FMPreviewIconEngine::~FMPreviewIconEngine()
{
    //	if(m_p)
    //		delete m_p;
}

void FMPreviewIconEngine::paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State)
{
    // The preview and nothing else: the tile around it is FMPreviewDelegate's.
    if (m_p.isNull())
        return;
    painter->save();
    painter->translate(rect.x(), rect.y());
    const QRect r(0, 0, rect.width(), rect.height());
    QRect tr(r);
    tr.translate(0, (r.height() - m_p.height()) / 2);
    if (mode == QIcon::Selected) {
        QImage hm(m_p.toImage().convertToFormat(QImage::Format_Indexed8));
        hm.setColorTable(actualSelPalette(hm.colorTable()));
        painter->drawPixmap(tr, QPixmap::fromImage(hm), r);
    } else {
        painter->drawPixmap(tr, m_p, r);
    }
    painter->restore();
}

FMPreviewDelegate::FMPreviewDelegate(FMPreviewView *view)
    : QStyledItemDelegate(view)
    , m_view(view)
{
}

int FMPreviewDelegate::captionHeight()
{
    if (!typotek::getInstance()->getPreviewSubtitled())
        return 0;
    return QFontMetrics(QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont)).height() + FM_TILE_PADDING;
}

QRect FMPreviewDelegate::tileRect(const QStyleOptionViewItem &option)
{
    return option.rect.adjusted(FM_TILE_MARGIN, FM_TILE_MARGIN, -FM_TILE_MARGIN, -FM_TILE_MARGIN);
}

QRect FMPreviewDelegate::checkRect(const QStyleOptionViewItem &option) const
{
    const QStyle *style(m_view->style());
    const QSize box(style->pixelMetric(QStyle::PM_IndicatorWidth, &option, m_view), style->pixelMetric(QStyle::PM_IndicatorHeight, &option, m_view));
    const QRect tile(tileRect(option));
    const int caption(captionHeight());
    // beside the name when there is one, otherwise in the corner of the preview
    const int top(caption > 0 ? tile.bottom() - caption + (caption - box.height()) / 2 : tile.top() + FM_TILE_PADDING);
    return QRect(QPoint(tile.right() - FM_TILE_PADDING - box.width() + 1, top), box);
}

QSize FMPreviewDelegate::sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const
{
    return m_view->cellSize();
}

void FMPreviewDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const bool selected(option.state.testFlag(QStyle::State_Selected));
    const bool hovered(option.state.testFlag(QStyle::State_MouseOver));
    const QPalette &palette(option.palette);
    const QRect tile(tileRect(option));
    const int caption(captionHeight());

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    QPainterPath outline;
    const qreal radius(6.0);
    outline.addRoundedRect(QRectF(tile).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    painter->setPen(QPen(palette.color((selected || hovered) ? QPalette::Highlight : QPalette::Mid), 1));
    painter->setBrush(palette.color(selected ? QPalette::Highlight : QPalette::Base));
    painter->drawPath(outline);

    const QRect previewRect(tile.adjusted(1, 1, -1, -1 - caption));
    painter->save();
    painter->setClipPath(outline);
    index.data(Qt::DecorationRole).value<QIcon>().paint(painter, previewRect, Qt::AlignCenter, selected ? QIcon::Selected : QIcon::Normal);
    painter->restore();

    const QRect check(checkRect(option));
    if (caption > 0) {
        const QFont font(QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont));
        const QRect textRect(QPoint(tile.left() + FM_TILE_PADDING, tile.bottom() - caption + 1), QPoint(check.left() - FM_TILE_PADDING, tile.bottom()));
        painter->setFont(font);
        painter->setPen(palette.color(selected ? QPalette::HighlightedText : QPalette::Text));
        painter->drawText(textRect,
                          Qt::AlignLeft | Qt::AlignVCenter,
                          QFontMetrics(font).elidedText(index.data(FMPreviewModel::CaptionRole).toString(), Qt::ElideRight, textRect.width()));
    }

    const QVariant checkState(index.data(Qt::CheckStateRole));
    if (checkState.isValid()) {
        const auto state(static_cast<Qt::CheckState>(checkState.toInt()));
        if (state != Qt::Unchecked || hovered || selected) {
            QStyleOptionViewItem box(option);
            box.rect = check;
            box.state = QStyle::State_Enabled;
            if (state == Qt::Checked)
                box.state |= QStyle::State_On;
            else if (state == Qt::PartiallyChecked)
                box.state |= QStyle::State_NoChange;
            else
                box.state |= QStyle::State_Off;
            m_view->style()->drawPrimitive(QStyle::PE_IndicatorItemViewItemCheck, &box, painter, m_view);
        }
    }
    painter->restore();
}

bool FMPreviewDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index)
{
    const QEvent::Type type(event->type());
    if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonRelease && type != QEvent::MouseButtonDblClick)
        return false;
    const auto *mouse(static_cast<QMouseEvent *>(event));
    if (mouse->button() != Qt::LeftButton || !checkRect(option).contains(mouse->position().toPoint()))
        return false;
    if (!index.data(Qt::CheckStateRole).isValid())
        return false;
    // a press or a double click on the box is the box's: it must not open the family
    if (type == QEvent::MouseButtonRelease) {
        const bool activated(index.data(Qt::CheckStateRole).toInt() == Qt::Checked);
        model->setData(index, activated ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
    }
    return true;
}

void FMPreviewIconEngine::addPixmap(const QPixmap &pixmap, QIcon::Mode, QIcon::State)
{
    m_p = pixmap;
}

FMPreviewModel::FMPreviewModel(QObject *pa, FMPreviewView *wPa, QList<FontItem *> db)
    : QAbstractListModel(pa)
    , m_view(wPa)
    , base(db)
    , m_previews(600)
{
    familyMode = false;
    styleTooltipName = FMConfig::value(QStringLiteral("Preview/StyleTooltipName"), QStringLiteral("font-weight:bold;")).toString();
    styleTooltipPath = FMConfig::value(QStringLiteral("Preview/StyleTooltipPath"), QStringLiteral("font-weight:normal;font-size:small;")).toString();
    styleTooltipTags =
        FMConfig::value(QStringLiteral("Preview/StyleTooltipTags"), QStringLiteral("text-align:right;font-weight:normal;font-size:small;font-style:italic;"))
            .toString();

    FMConfig::setValue(QStringLiteral("Preview/StyleTooltipName"), styleTooltipName);
    FMConfig::setValue(QStringLiteral("Preview/StyleTooltipPath"), styleTooltipPath);
    FMConfig::setValue(QStringLiteral("Preview/StyleTooltipTags"), styleTooltipTags);
}

FontItem *FMPreviewModel::fontAt(int row, int *instanceIndex) const
{
    FontItem *fit(nullptr);
    int instance(-1);
    if (instanceMode && !rows.isEmpty()) {
        if (row >= 0 && row < rows.size()) {
            fit = rows.at(row).font;
            instance = rows.at(row).instance;
        }
    } else if (base.isEmpty()) {
        fit = FMFontDb::DB()->getFilteredFonts(true).value(row);
    } else {
        fit = base.value(row);
    }
    if (instanceIndex)
        *instanceIndex = instance;
    return fit;
}

QList<FontItem *> FMPreviewModel::checkedFonts(FontItem *font) const
{
    if (familyMode)
        return FMFontDb::DB()->FamilySet(font->family());
    return {font};
}

bool FMPreviewModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (!index.isValid() || role != Qt::CheckStateRole)
        return false;
    FontItem *fit(fontAt(index.row()));
    if (!fit)
        return false;
    const bool activate(value.toInt() == Qt::Checked);
    QList<FontItem *> fonts;
    for (const auto all = checkedFonts(fit); auto *f : all) {
        if (f->isActivated() != activate)
            fonts << f;
    }
    if (fonts.isEmpty())
        return false;

    // errors() empties the list of what went wrong before
    FMActivate::getInstance()->errors();
    FMActivate::getInstance()->activate(fonts, activate);
    const QMap<QString, QString> failed(FMActivate::getInstance()->errors());
    if (!failed.isEmpty()) {
        FMActivationReport report(m_view, failed);
        report.exec();
    }
    // a font of a variable family has a row for each of its instances
    Q_EMIT QAbstractItemModel::dataChanged(this->index(0), this->index(rowCount(QModelIndex()) - 1), {Qt::CheckStateRole});
    Q_EMIT activationChanged();
    return true;
}

QVariant FMPreviewModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QVariant();

    int instanceIndex(-1);
    FontItem *fit(fontAt(index.row(), &instanceIndex));
    if (!fit)
        return QVariant();
    FontNamedInstance instance;
    if (instanceIndex >= 0)
        instance = fit->namedInstances().value(instanceIndex);

    if (role == Qt::DisplayRole || role == CaptionRole) {
        if (instanceIndex >= 0)
            return QString(fit->family() + QLatin1Char(' ') + instance.name);
        if (!familyMode)
            return fit->fancyName();
        if (role == Qt::DisplayRole)
            return fit->family();
        return i18ncp("@item a family in the list of fonts: %2 its name, %1 how many fonts it has",
                      "%2 · %1 style",
                      "%2 · %1 styles",
                      FMFontDb::DB()->FamilySet(fit->family()).size(),
                      fit->family());
    } else if (role == Qt::CheckStateRole) {
        bool hasActive(false);
        bool hasNotActive(false);
        for (const auto fonts = checkedFonts(fit); auto *f : fonts) {
            if (f->isActivated())
                hasActive = true;
            else
                hasNotActive = true;
            if (hasActive && hasNotActive)
                return Qt::PartiallyChecked;
        }
        return hasActive ? Qt::Checked : Qt::Unchecked;
    } else if (role == Qt::DecorationRole) {
        QString word;
        if (instanceIndex >= 0) {
            // the style is the one of the instance, not the one of the file
            word = typotek::getInstance()->word(nullptr);
            if (word.isEmpty())
                word = specString;
            word.replace(QLatin1String("<variant>"), instance.name);
            word.replace(QLatin1String("<name>"), QString(fit->family() + QLatin1Char(' ') + instance.name));
            word.replace(QLatin1String("<family>"), fit->family());
        } else if (specString.isEmpty())
            word = typotek::getInstance()->word(fit);
        else
            word = typotek::getInstance()->word(fit, specString);

        const QColor bgColor(QApplication::palette().color(QPalette::Base));
        const QColor fgColor(QApplication::palette().color(QPalette::Text));
        const int width(m_view->getUsedWidth());
        const QString key(fit->path() + QLatin1Char('|') + QString::number(instanceIndex) + QLatin1Char('|') + QString::number(width) + QLatin1Char('|')
                          + QString::number(typotek::getInstance()->getPreviewSize()) + QLatin1Char('|') + QString::number(fgColor.rgba(), 16)
                          + QString::number(bgColor.rgba(), 16) + QLatin1Char('|') + word);
        QPixmap *cached(m_previews.object(key));
        if (!cached) {
            cached = new QPixmap(fit->oneLinePreviewPixmap(word, fgColor, bgColor, width, 0, instance.coords));
            // a font that is still being downloaded has no preview yet, and gets one later
            if (cached->isNull()) {
                delete cached;
                cached = nullptr;
            } else {
                m_previews.insert(key, cached);
                cached = m_previews.object(key);
            }
        }
        auto pie(new FMPreviewIconEngine);
        QIcon ic(pie);
        if (cached)
            ic.addPixmap(*cached);

        return ic;
    } else if (role == Qt::ToolTipRole) {
        if (familyMode) {
            QList<FontItem *> fam(FMFontDb::DB()->FamilySet(fit->family()));
            QString sRet;
            sRet += "<div style=\"" + styleTooltipName + "\">" + fit->family() + " (" + QString::number(fam.size()) + ")</div>";
            sRet += "<div style=\"" + styleTooltipTags + "\">" + fit->tags().join(QString(", ")) + "</div>";

            for (auto *ffi : std::as_const(fam)) {
                QString style(ffi->variant());
                if (ffi->isVariable()) {
                    // the named instances of a variable font are its styles
                    QStringList names;
                    const QList<FontNamedInstance> instances(ffi->namedInstances());
                    for (const FontNamedInstance &instance : instances)
                        names << instance.name;
                    style = i18nc("@info:tooltip a variable font and its named instances, %1 the style name, %2 the instances",
                                  "%1 (variable: %2)",
                                  ffi->variant(),
                                  names.join(QStringLiteral(", ")));
                }
                sRet += "<div style=\"" + styleTooltipPath + "\">" + style + "</div>";
            }
            return sRet;
        }
        if (FMPreviewDelegate::captionHeight() > 0) {
            return QString("<div style=\"" + styleTooltipPath + "\">" + fit->path() + "</div>");
        } else {
            QString complete;
            complete += "<div style=\"" + styleTooltipName + "\">" + fit->fancyName() + "</div>";
            complete += "\n";
            complete += "<div style=\"" + styleTooltipPath + "\">" + fit->path() + "</div>";
            return complete;
        }
    } else if (role == PathRole) {
        return fit->path();
    } else if (role == InstanceRole) {
        return instanceIndex;
    }

    // fall back
    return QVariant();
}

Qt::ItemFlags FMPreviewModel::flags(const QModelIndex &) const
{
    return (Qt::ItemIsEnabled | Qt::ItemIsSelectable);
}

int FMPreviewModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid() || !typotek::getInstance()->getTheMainView())
        return 0;
    int cl(0);
    if (instanceMode && !rows.isEmpty())
        cl = rows.size();
    else if (base.isEmpty())
        cl = FMFontDb::DB()->getFilteredFonts(true).size();
    else
        cl = base.size();
    return cl;
}

void FMPreviewModel::dataChanged()
{
    m_previews.clear();
    // qualified: this class has a dataChanged() of its own, which hides the signal
    Q_EMIT QAbstractItemModel::dataChanged(index(0), index(rowCount(QModelIndex()) - 1));
    m_view->updateLayout();
    Q_EMIT layoutChanged();
}

void FMPreviewModel::resetBase(QList<FontItem *> db)
{
    base = db;
    rows.clear();
    if (instanceMode) {
        for (FontItem *font : std::as_const(base)) {
            const int instances(font && font->isVariable() ? int(font->namedInstances().size()) : 0);
            if (instances == 0)
                rows << Row{font, -1};
            for (int i(0); i < instances; ++i)
                rows << Row{font, i};
        }
    }
    dataChanged();
}

QModelIndex FMPreviewModel::indexOf(FontItem *font, int instance) const
{
    if (!instanceMode || rows.isEmpty()) {
        const int row(base.indexOf(font));
        return row < 0 ? QModelIndex() : index(row);
    }
    for (int row(0); row < rows.size(); ++row) {
        if (rows.at(row).font == font && rows.at(row).instance == instance)
            return index(row);
    }
    return QModelIndex();
}

QList<FontItem *> FMPreviewModel::getBase()
{
    if (base.isEmpty())
        return FMFontDb::DB()->getFilteredFonts(true);
    else
        return base;
}

FMPreviewView::FMPreviewView(QWidget *parent)
    : QListView(parent)
    , columns(1)
{
    dragFlag = false;
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::DragDrop);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSelectionRectVisible(false);
    setItemDelegate(new FMPreviewDelegate(this));
    // the check box of a tile shows under the pointer
    viewport()->setAttribute(Qt::WA_Hover, true);
    connect(typotek::getInstance(), &typotek::previewHasChanged, this, &FMPreviewView::previewChanged);
}

void FMPreviewView::previewChanged()
{
    fitColumns();
    if (auto *previews = qobject_cast<FMPreviewModel *>(model()))
        previews->dataChanged();
    doItemsLayout();
}

void FMPreviewView::wheelEvent(QWheelEvent *event)
{
    // Ctrl and the wheel change the size of the previews, as they zoom a page elsewhere
    if (!event->modifiers().testFlag(Qt::ControlModifier) || event->angleDelta().y() == 0) {
        QListView::wheelEvent(event);
        return;
    }
    typotek::getInstance()->stepPreviewSize(event->angleDelta().y() > 0 ? 1 : -1);
    event->accept();
}

bool FMPreviewView::moveTo(const QString &fname)
{
    QList<FontItem *> fl(reinterpret_cast<FMPreviewModel *>(model())->getBase());

    QString uname(fname.toUpper());
    const int fl_count(fl.size());
    int rFont(fl_count);
    for (int i(0); i < fl_count; ++i) {
        QString pname(fl[i]->fancyName().toUpper());
        pname.truncate(uname.size());
        if (uname == pname) {
            rFont = i;
            break;
        }
    }

    if (rFont != fl_count) {
        auto mod(reinterpret_cast<QAbstractListModel *>(model()));
        QModelIndex mi(mod->index(rFont));
        if (mi.isValid()) {
            selectionModel()->setCurrentIndex(mi, QItemSelectionModel::ClearAndSelect);
            // scrollTo ( mi );
            return true;
        }
    }

    return false;
}

void FMPreviewView::setNumCol(int n)
{
    if (columns == n)
        return;
    columns = n;
    if (!model())
        return; // not set up yet: the first resize fits the columns
    fitColumns();
    doItemsLayout();
    if (currentIndex().isValid())
        scrollTo(currentIndex());
}

void FMPreviewView::resizeEvent(QResizeEvent *event)
{
    fitColumns();
    QListView::resizeEvent(event);
}

void FMPreviewView::fitColumns()
{
    int actualWidth(width() - 20); // if we use the viewport size, it becomes funny when a resize shows/hides the scrollbar
    setSpacing(0);
    // the preview is drawn 1.3 times the size high: a little air around it, then the name
    const int previewHeight(qRound(1.7 * typotek::getInstance()->getPreviewSize() * typotek::getInstance()->getDpiY() / 72.0));
    const int cellHeight(previewHeight + FMPreviewDelegate::captionHeight() + 2 * FM_TILE_MARGIN + 2);

    if (columns == 1) {
        // less the margins of the cell, or the right end of the tile is cut off
        usedWidth = actualWidth - 12;
        // no grid: a cell is as wide as its preview, which is as wide as the view
        setGridSize(QSize());
        m_cellSize = QSize(usedWidth + 2 * FM_TILE_MARGIN, cellHeight);
    } else {
        int minCellWidth(FM_MINIMUM_PREVIEW_WIDTH + 6);
        const double cNr(qMax(1, qRound(double(actualWidth) / minCellWidth)));
        minCellWidth = qRound((double(actualWidth) / cNr) - 6);
        m_cellSize = QSize(minCellWidth, cellHeight);
        setGridSize(m_cellSize);
        usedWidth = minCellWidth - 2 * FM_TILE_MARGIN;
    }
    setIconSize(QSize(usedWidth, previewHeight));
}

void FMPreviewView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        startDragPoint = event->pos();
        dragFlag = false;
        //		const QModelIndex idx ( indexAt(startDragPoint) );
        //		if(idx.isValid())
        //			emit pressed(idx);
    }
    QListView::mousePressEvent(event);
}

void FMPreviewView::mouseMoveEvent(QMouseEvent *event)
{
    if (!(event->modifiers().testFlag(Qt::ControlModifier)))
        return;
    if (!(event->buttons() & Qt::LeftButton))
        return;
    if ((event->pos() - startDragPoint).manhattanLength() < QApplication::startDragDistance())
        return;

    auto m(reinterpret_cast<FMPreviewModel *>(model()));
    if (m && m->getFamilyMode())
        return;
    // Create a window with the current preview
    if (currentIndex().isValid() && (!dragFlag)) {
        dragFlag = true;
        //		FontItem * sf(typotek::getInstance()->getSelectedFont());
        QModelIndex idx = indexAt(startDragPoint);
        QString fname = idx.data(FMPreviewModel::PathRole).toString();
        if (!fname.isEmpty()) {
            FontItem *sf(FMFontDb::DB()->Font(fname));
            if (sf)
                FMFloatingPreview::create(sf, QRect(event->globalPosition().toPoint(), QSize(width(), 1)));
        }
    }
}

void FMPreviewView::keyPressEvent(QKeyEvent *event)
{
    qCDebug(FONTMATRIX_LOG) << "FMPreviewView::keyPressEvent" << event;
    if ((!event->text().isEmpty()) && (event->text().at(0).isLetterOrNumber()))
        Q_EMIT keyPressed(event->text());
    else
        QListView::keyPressEvent(event);
}

void FMPreviewView::updateLayout()
{
    update();
}

void FMPreviewView::setCurrentFont(const QString &name)
{
    QList<FontItem *> fl(reinterpret_cast<FMPreviewModel *>(model())->getBase());

    const int fl_count(fl.size());
    int rFont(fl_count);
    for (int i(0); i < fl_count; ++i) {
        if (fl[i]->path() == name) {
            rFont = i;
            break;
        }
    }

    if (rFont != fl_count) {
        auto mod(reinterpret_cast<QAbstractListModel *>(model()));
        QModelIndex mi(mod->index(rFont));
        if (mi.isValid()) {
            selectionModel()->setCurrentIndex(mi, QItemSelectionModel::ClearAndSelect);
            // scrollTo ( mi );
        }
    }
}

#include "moc_fmpreviewlist.cpp"
