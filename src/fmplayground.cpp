/*
    SPDX-FileCopyrightText: 2008 Pierre Marchand <pierremarc@oep-h.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "fmplayground.h"
#include "fmglyphhighlight.h"
#include "fontitem.h"
#include "fontmatrix_debug.h"
#include "mainviewwidget.h"
#include "playwidget.h"
#include "typotek.h"

#include <QApplication>
#include <QClipboard>
#include <QDebug>
#include <QMouseEvent>
#include <QScrollBar>
#include <QWheelEvent>

#include <KLocalizedString>
#include <QPainter>

#ifdef HAVE_QTOPENGL
#include <QGLWidget>
#endif

FMPlayGround::FMPlayGround(QWidget *parent)
    : QGraphicsView(parent)
{
#ifdef HAVE_QTOPENGL
    QGLFormat glfmt;
    glfmt.setSampleBuffers(true);
    QGLWidget *glwgt = new QGLWidget(glfmt);
    if (glwgt->format().sampleBuffers()) {
        setViewport(glwgt);
        qCDebug(FONTMATRIX_LOG) << "opengl enabled - DirectRendering(" << glwgt->format().directRendering() << ") - SampleBuffers("
                                << glwgt->format().sampleBuffers() << ")";
    } else {
        qCDebug(FONTMATRIX_LOG) << "opengl disabled - DirectRendering(" << glwgt->format().directRendering() << ") - SampleBuffers("
                                << glwgt->format().sampleBuffers() << ")";
        delete glwgt;
    }
#endif

    setInteractive(true);
    setDragMode(RubberBandDrag);
    setRenderHint(QPainter::Antialiasing);
    setBackgroundBrush(Qt::white);

    isPanning = false;
    CursorPos.rx() = 100;
    CursorPos.ry() = 100;
    BlinkPos = CursorPos;
    CursorTimer = new QTimer(this);
    CursorTimer->setInterval(1000);
    CursorTimer->stop();
    connect(CursorTimer, &QTimer::timeout, this, &FMPlayGround::blinkCursor);
}

FMPlayGround::~FMPlayGround() = default;

void FMPlayGround::mousePressEvent(QMouseEvent *e)
{
    closeLine();
    mouseStartPoint = e->pos();
    if (e->button() == Qt::MiddleButton) {
        isPanning = true;
        return;
    }
    QGraphicsView::mousePressEvent(e);
    QList<QGraphicsItem *> sel(scene()->selectedItems());
    if (sel.isEmpty()) {
        curSelRect = QRectF();
    } else {
        for (auto *i : std::as_const(sel)) {
            curSelRect = curSelRect.united(i->boundingRect());
        }
        curSelRect = mapFromScene(curSelRect).boundingRect();
    }
}

void FMPlayGround::mouseReleaseEvent(QMouseEvent *e)
{
    if (isPanning) {
        isPanning = false;
        return;
    } else if ((e->button() == Qt::LeftButton)) {
        QRect cursorArea(mouseStartPoint.x() - 2, mouseStartPoint.y() - 2, 4, 4);

        if (!curSelRect.contains(e->pos())) {
            if (cursorArea.contains(e->pos())) {
                BlinkPos = CursorPos = mapToScene(e->pos());
                blinkCursor();
                CursorTimer->start();
            }
        }
    }
    QGraphicsView::mouseReleaseEvent(e);
}

void FMPlayGround::mouseMoveEvent(QMouseEvent *e)
{
    if (isPanning) {
        QPointF pos(e->pos());
        int vDelta(qRound(mouseStartPoint.y() - pos.y()));
        int hDelta(qRound(mouseStartPoint.x() - pos.x()));
        verticalScrollBar()->setValue(verticalScrollBar()->value() + vDelta);
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() + hDelta);
        mouseStartPoint = pos;
        return;
    }
    QGraphicsView::mouseMoveEvent(e);
}

void FMPlayGround::wheelEvent(QWheelEvent *e)
{
    QPoint angleDelta = e->angleDelta();
    if (e->modifiers().testFlag(Qt::ControlModifier) && angleDelta.y() != 0) {
        Q_EMIT pleaseZoom(angleDelta.y());
    } else {
        if (angleDelta.y() != 0)
            verticalScrollBar()->setValue(verticalScrollBar()->value() - angleDelta.y());
        if (angleDelta.x() != 0)
            horizontalScrollBar()->setValue(horizontalScrollBar()->value() - angleDelta.x());
    }
}

void FMPlayGround::keyReleaseEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Delete)
        removeLine();
    else if (e->key() == Qt::Key_Escape) {
        deselectAll();
        closeLine();
    } else if ((e->key() == Qt::Key_Enter) || (e->key() == Qt::Key_Return)) {
        closeLine();
        blinkCursor();
        CursorTimer->start();
    } else if (e->key() == Qt::Key_Backspace) {
        if (curString.size() > 0) {
            curString.chop(1);
            updateLine();
        } else
            removeLine();
    } else if (e->modifiers().testFlag(Qt::ControlModifier)) {
        if (Qt::Key_A == e->key()) {
            closeLine();
            for (auto *gi : std::as_const(glyphLines)) {
                gi->setSelected(true);
            }
        } else if (Qt::Key_V == e->key()) {
            QString subtype(QStringLiteral("plain"));
            QString clipText(QApplication::clipboard()->text(subtype, QClipboard::Clipboard));
            if (!clipText.isEmpty()) {
                QStringList cs(clipText.split(QStringLiteral("\n")));
                bool first(true);
                for (const auto &s : std::as_const(cs)) {
                    if (first) {
                        first = false;
                        curString += s;
                    } else
                        curString = s;
                    updateLine();
                    closeLine();
                }
            }
        }

    } else {
        if (!e->text().isEmpty()) {
            curString += e->text();
            updateLine();
        }
    }
}

void FMPlayGround::leaveEvent(QEvent *)
{
    closeLine();
}

void FMPlayGround::paintEvent(QPaintEvent *e)
{
    QGraphicsView::paintEvent(e);
    if (!glyphLines.isEmpty() || !curString.isEmpty())
        return;
    // the page is white whatever the colour scheme: grey reads on it
    QPainter painter(viewport());
    painter.setPen(Qt::gray);
    QFont hint(font());
    hint.setPointSizeF(hint.pointSizeF() * 1.3);
    painter.setFont(hint);
    const int margin(viewport()->width() / 6);
    painter.drawText(viewport()->rect().adjusted(margin, 0, -margin, 0),
                     Qt::AlignCenter | Qt::TextWordWrap,
                     i18nc("@info the empty playground",
                           "Click where a line should start and type.\nIt is set in the current font; choose another font in the main window for the next "
                           "line.\nLines can be dragged, and Delete removes the selected ones."));
}

void FMPlayGround::displayGlyphs(const QString &spec, FontItem *fontI, double fontS)
{
    ensureVisible(CursorPos.x(), CursorPos.y(), spec.size(), fontS * 1.5);
    bool backedR(fontI->rasterFreetype());
    fontI->setFTRaster(false);
    // We deactivate "non-latin" layout atm
    //	TextProgression *tp = TextProgression::getInstance();
    QPointF pen(CursorPos);

    for (const auto glyphsList = fontI->glyphs(spec, fontS); const auto &g : glyphsList) {
        QGraphicsPathItem *glyph(fontI->itemFromGindex(g.glyph, fontS));
        if (!glyph)
            continue;
        curLine << glyph;
        //		if ( tp->inLine() == TextProgression::INLINE_RTL )
        //		{
        //			pen.rx() -= g.xadvance ;
        //		}
        //		else if ( tp->inLine() == TextProgression::INLINE_BTT )
        //		{
        //			pen.ry() -= g.yadvance ;
        //		}
        glyph->setPen(Qt::NoPen);
        scene()->addItem(glyph);
        glyph->setPos(pen.x() + (g.xoffset), pen.y() - (g.yoffset));
        //		if ( tp->inLine() == TextProgression::INLINE_LTR )
        pen.rx() += g.xadvance;
        //		else if ( tp->inLine() == TextProgression::INLINE_TTB )
        //			pen.ry() += g.yadvance;
    }
    fontI->setFTRaster(backedR);
    BlinkPos = pen;
}

void FMPlayGround::updateLine()
{
    CursorTimer->stop();
    FontItem *fi(typotek::getInstance()->getTheMainView()->selectedOrCurrentFont());
    if (fi) {
        for (auto *item : std::as_const(curLine))
            delete item;
        curLine.clear();
        displayGlyphs(curString, fi, PlayWidget::getInstance()->playFontSize());
        blinkCursor();
    }
    CursorTimer->start();
    viewport()->update(); // the hint goes with the first letter
}

void FMPlayGround::closeLine()
{
    CursorTimer->stop();
    if (!curLine.isEmpty()) {
        QGraphicsItemGroup *git(scene()->createItemGroup(curLine));
        CursorPos.ry() += PlayWidget::getInstance()->playFontSize() * 1.5;
        curLine.clear();
        curString.clear();
        git->setFlags(QGraphicsItem::ItemIsMovable | QGraphicsItem::ItemIsSelectable | QGraphicsItem::ItemIsFocusable);
        git->setCursor(QCursor(Qt::OpenHandCursor));
        FontItem *fi(typotek::getInstance()->getTheMainView()->selectedOrCurrentFont());
        if (fi)
            git->setToolTip(QStringLiteral("<strong>%1</strong><br/><em>%2<em/>").arg(fi->fancyName(), fi->path()));
        glyphLines << git;
    }
    BlinkPos = CursorPos;
}

void FMPlayGround::deselectAll()
{
    for (auto *gi : std::as_const(glyphLines)) {
        gi->setSelected(false);
    }
}

QStringList FMPlayGround::fontnameList()
{
    QStringList ret;
    QList<QGraphicsItem *> itemList(scene()->items());
    for (int i(0); i < itemList.size(); ++i) {
        if (itemList[i]->data(GLYPH_DATA_GLYPH).toString() == QLatin1String("glyph")) {
            QString s(itemList[i]->data(GLYPH_DATA_FONTNAME).toString());
            if (!ret.contains(s))
                ret << s;
        }
    }

    return ret;
}

QList<QGraphicsItemGroup *> FMPlayGround::getLines()
{
    return glyphLines;
}

QRectF FMPlayGround::getMaxRect()
{
    QRectF allrect(0, 0, 0, 0);
    QList<QGraphicsItemGroup *> lit = glyphLines;
    for (int i = 0; i < lit.size(); ++i) {
        // 		qDebug()<< lit.at(i)->data(GLYPH_DATA_FONTNAME).toString();
        //
        // 			if ( lit[i]->sceneBoundingRect().bottomRight().y() > allrect.bottomRight().y()
        // 						  || lit[i]->sceneBoundingRect().bottomRight().x() > allrect.bottomRight().x()
        // 						  || lit[i]->sceneBoundingRect().topLeft().y() > allrect.topLeft().y()
        // 						  || lit[i]->sceneBoundingRect().topRight().y() > allrect.topRight().y()
        // 			   )
        allrect = allrect.united(lit[i]->sceneBoundingRect());
    }
    qCDebug(FONTMATRIX_LOG) << "FMPlayGround::getMaxRect = " << allrect;
    return allrect;
}

void FMPlayGround::removeLine()
{
    QList<QGraphicsItemGroup *> tmpL(glyphLines);
    for (auto *ig : tmpL) {
        if (ig->isSelected()) {
            scene()->removeItem(ig);
            glyphLines.removeAll(ig);
            delete ig;
        }
    }
    viewport()->update(); // the hint is back with the last line gone
}

void FMPlayGround::blinkCursor()
{
    double h(PlayWidget::getInstance()->playFontSize());
    new FMGlyphHighlight(scene(), QRectF(BlinkPos.x() - 1, BlinkPos.y() - h, 1, h));
}

#include "moc_fmplayground.cpp"
