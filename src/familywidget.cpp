/*
    SPDX-FileCopyrightText: 2010 Pierre Marchand <pierre@oep-h.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "familywidget.h"
#include "chartwidget.h"
#include "floatingwidgetsregister.h"
#include "fmactivate.h"
#include "fmactivationreport.h"
#include "fmfontdb.h"
#include "fminfodisplay.h"
#include "fmpreviewlist.h"
#include "fmvariants.h"
#include "fontitem.h"
#include "samplewidget.h"
#include "typotek.h"
#include "ui_familywidget.h"

#include <KLocalizedString>
#include <QColor>
#include <QDebug>
#include <QIcon>
#include <QListWidgetItem>
#include <QShortcut>
#include <QSignalBlocker>
#include <QTabBar>
#include <QVBoxLayout>

/// the pages in the order of their tabs
static const QList<int> tabPages{FAMILY_VIEW_SAMPLE, FAMILY_VIEW_CHART, FAMILY_VIEW_INFO};

FamilyWidget::FamilyWidget(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::FamilyWidget)
    , sample(nullptr)
    , chart(nullptr)
    , currentIndex(0)
    , currentPage(FAMILY_VIEW_INFO)
{
    ui->setupUi(this);

    ui->familyPreview->setNumCol(1);
    ui->familyPreview->setModelColumn(1);
    ui->familyPreview->setViewMode(QListView::IconMode);
    ui->familyPreview->setIconSize(
        QSize(ui->familyPreview->width(), 1.3 * typotek::getInstance()->getPreviewSize() * typotek::getInstance()->getDpiY() / 72.0));
    ui->familyPreview->setUniformItemSizes(true);
    ui->familyPreview->setMovement(QListView::Static);

    previewModel = new FMPreviewModel(this, ui->familyPreview);
    previewModel->setSpecString(QStringLiteral("<variant>"));
    previewModel->setInstanceMode(true);
    ui->familyPreview->setModel(previewModel);

    // The name of the family is the title of the page.
    QFont titleFont(ui->familyLabel->font());
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.2);
    ui->familyLabel->setFont(titleFont);

    // The tabs sit on the page they choose, which is the right part of the splitter.
    tabBar = new QTabBar(this);
    tabBar->setExpanding(false);
    tabBar->setDrawBase(true);
    tabBar->addTab(i18nc("@title:tab a text set in the font", "Sample"));
    tabBar->addTab(i18nc("@title:tab the glyphs of the font", "Chart"));
    tabBar->addTab(i18nc("@title:tab what the font says about itself", "Info"));
    auto *pages = new QWidget(this);
    auto *pagesLayout = new QVBoxLayout(pages);
    pagesLayout->setContentsMargins(0, 0, 0, 0);
    pagesLayout->setSpacing(0);
    pagesLayout->addWidget(tabBar);
    pagesLayout->addWidget(ui->displayStack);
    ui->splitter->addWidget(pages);
    ui->splitter->setStretchFactor(0, 0);
    ui->splitter->setStretchFactor(1, 1);
    connect(tabBar, &QTabBar::currentChanged, this, [this](int tab) {
        showPage(tabPages.value(tab, FAMILY_VIEW_SAMPLE));
    });

    connect(ui->returnListButton, &QToolButton::clicked, this, &FamilyWidget::backToList);
    // not the shortcut of the button: setText() takes that away again
    for (const QKeySequence &keys : {QKeySequence(QKeySequence::Back), QKeySequence(Qt::Key_Escape)}) {
        auto *back = new QShortcut(keys, this);
        connect(back, &QShortcut::activated, this, &FamilyWidget::backToList);
    }
    connect(ui->familyCheck, &QCheckBox::clicked, this, &FamilyWidget::toggleFamily);
    // a check box of the list of styles changed what the one of the header sums up
    connect(previewModel, &FMPreviewModel::activationChanged, this, [this]() {
        updateFamilyCheck();
        Q_EMIT familyStateChanged();
    });
    connect(ui->familyPreview, &FMPreviewView::widthChanged, this, &FamilyWidget::slotPreviewUpdateSize);
    connect(ui->familyPreview, &FMPreviewView::activated, this, &FamilyWidget::slotPreviewSelected);
    connect(ui->familyPreview, &FMPreviewView::clicked, this, &FamilyWidget::slotPreviewSelected);
    connect(ui->familyPreview, &FMPreviewView::pressed, this, &FamilyWidget::slotPreviewSelected);
}

void FamilyWidget::showPage(int page)
{
    switch (page) {
    case FAMILY_VIEW_CHART:
        slotShowChart();
        break;
    case FAMILY_VIEW_INFO:
        slotShowInfo();
        break;
    default:
        slotShowSample();
        break;
    }
}

void FamilyWidget::updateFamilyCheck()
{
    bool some(false);
    bool all(true);
    for (const auto fonts = FMFontDb::DB()->FamilySet(family); auto *font : fonts) {
        if (font->isActivated())
            some = true;
        else
            all = false;
    }
    ui->familyCheck->setCheckState(!some ? Qt::Unchecked : (all ? Qt::Checked : Qt::PartiallyChecked));
}

void FamilyWidget::toggleFamily()
{
    const QList<FontItem *> family_(FMFontDb::DB()->FamilySet(family));
    bool all(!family_.isEmpty());
    for (auto *font : family_) {
        if (!font->isActivated())
            all = false;
    }
    // only the fonts whose state changes: the others would be reported as errors
    QList<FontItem *> fonts;
    for (auto *font : family_) {
        if (font->isActivated() == all)
            fonts << font;
    }
    // errors() empties the list of what went wrong before
    FMActivate::getInstance()->errors();
    FMActivate::getInstance()->activate(fonts, !all);
    const QMap<QString, QString> failed(FMActivate::getInstance()->errors());
    if (!failed.isEmpty()) {
        FMActivationReport report(this, failed);
        report.exec();
    }
    updateFamilyCheck();
    previewModel->dataChanged();
    Q_EMIT familyStateChanged();
}

FamilyWidget::~FamilyWidget()
{
    delete ui;
}

TagsWidget *FamilyWidget::tagWidget()
{
    return ui->tagsWidget;
}

void FamilyWidget::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    switch (e->type()) {
    case QEvent::LanguageChange:
        ui->retranslateUi(this);
        break;
    default:
        break;
    }
}

void FamilyWidget::keyPressEvent(QKeyEvent *event)
{
    // Ctrl+PageUp and Ctrl+PageDown go through the tabs, round and round
    if (event->modifiers().testFlag(Qt::ControlModifier) && (event->key() == Qt::Key_PageUp || event->key() == Qt::Key_PageDown)) {
        const int step(event->key() == Qt::Key_PageDown ? 1 : tabBar->count() - 1);
        tabBar->setCurrentIndex((tabBar->currentIndex() + step) % tabBar->count());
        return;
    }
    QWidget::keyPressEvent(event);
}

void FamilyWidget::slotPreviewUpdateSize(int w)
{
    ui->familyPreview->setIconSize(QSize(w, 1.3 * typotek::getInstance()->getPreviewSize() * typotek::getInstance()->getDpiY() / 72.0));
}

void FamilyWidget::setFamily(const QString &f)
{
    if (f != family) {
        family = f;
        ui->familyLabel->setText(family);
        updateFamilyCheck();
        QList<FontItem *> fl(FMVariants::Order(FMFontDb::DB()->FamilySet(family)));
        ui->tagsWidget->prepare(fl);
        previewModel->resetBase(fl);
        if (!fl.isEmpty()) {
            // a variable font is on the row of the instance it is shown at, if any
            FontItem *first(fl.first());
            curInstance = first->namedInstance();
            const QModelIndex row(previewModel->indexOf(first, curInstance));
            if (row.isValid())
                ui->familyPreview->setCurrentIndex(row);
            else
                ui->familyPreview->clearSelection();
            curVariant = first->path();
            followVariation();
            Q_EMIT fontSelected(curVariant);
        }
        delete sample;
        sample = nullptr;
        delete chart;
        chart = nullptr;

        uniBlock = QString();
        slotShowSample();
    }
}

void FamilyWidget::slotPreviewUpdate()
{
    previewModel->dataChanged();
}

void FamilyWidget::slotPreviewSelected(const QModelIndex &index)
{
    QString fid(index.data(FMPreviewModel::PathRole).toString());
    const int instance(index.data(FMPreviewModel::InstanceRole).toInt());
    if (fid != curVariant || instance != curInstance) {
        if (instance >= 0) {
            // the row of a named instance: the font is shown there from now on
            if (FontItem *font = FMFontDb::DB()->Font(fid)) {
                font->setVariationCoordinates(font->namedInstances().value(instance).coords);
                font->rememberVariation();
            }
        }
        curInstance = instance;
        curVariant = fid;
        // a click on the check box of a row chooses the row as well
        ui->familyPreview->setCurrentIndex(index);
        followVariation();
        if (chart != nullptr)
            uniBlock = reinterpret_cast<ChartWidget *>(chart)->currentBlock();
        delete sample;
        delete chart;
        sample = chart = nullptr;
        currentIndex = index.row();
        switch (currentPage) {
        case FAMILY_VIEW_INFO:
            slotShowInfo();
            break;
        case FAMILY_VIEW_SAMPLE:
            slotShowSample();
            break;
        case FAMILY_VIEW_CHART:
            slotShowChart();
            break;
        default:
            break;
        }

        Q_EMIT fontSelected(curVariant);
    }
}

void FamilyWidget::followVariation()
{
    disconnect(variationConnection);
    FontItem *font(FMFontDb::DB()->Font(curVariant));
    if (!font || !font->isVariable())
        return;
    // an instance chosen in the variations panel is chosen in the list too
    variationConnection = connect(font, &FontItem::variationChanged, this, [this, font]() {
        curInstance = font->namedInstance();
        const QModelIndex row(previewModel->indexOf(font, curInstance));
        if (row.isValid())
            ui->familyPreview->setCurrentIndex(row);
        else
            ui->familyPreview->clearSelection();
    });
}

void FamilyWidget::slotShowSample()
{
    FloatingWidget *fw(FloatingWidgetsRegister::Widget(curVariant, SampleWidget::Name));
    if (fw == nullptr) {
        if (nullptr == sample) {
            auto sw(new SampleWidget(curVariant, ui->pageSample));
            ui->displayStack->insertWidget(FAMILY_VIEW_SAMPLE, sw);
            sample = sw;
            connect(sample, &FloatingWidget::detached, this, &FamilyWidget::slotDetachSample);
        }
        ui->displayStack->setCurrentWidget(sample);
    } else {
        fw->show();
    }
    currentPage = FAMILY_VIEW_SAMPLE;
    updateButtons();
}

void FamilyWidget::slotShowInfo()
{
    FMInfoDisplay fid(FMFontDb::DB()->Font(curVariant), ui->webView->palette().color(QPalette::Text), ui->webView->palette().color(QPalette::PlaceholderText));
    ui->webView->setHtml(fid.getHtml());
    ui->displayStack->setCurrentIndex(FAMILY_VIEW_INFO);
    currentPage = FAMILY_VIEW_INFO;
    updateButtons();
}

void FamilyWidget::slotShowChart()
{
    FloatingWidget *fw(FloatingWidgetsRegister::Widget(curVariant, ChartWidget::Name));
    if (fw == nullptr) {
        if (nullptr == chart) {
            auto cw(new ChartWidget(curVariant, uniBlock, ui->pageChart));
            ui->displayStack->insertWidget(FAMILY_VIEW_CHART, cw);
            chart = cw;
            connect(chart, &FloatingWidget::detached, this, &FamilyWidget::slotDetachChart);
        }
        ui->displayStack->setCurrentWidget(chart);
    } else {
        fw->show();
    }
    currentPage = FAMILY_VIEW_CHART;
    updateButtons();
}

void FamilyWidget::slotDetachSample()
{
    disconnect(sample, &FloatingWidget::detached, this, &FamilyWidget::slotDetachSample);
    sample = nullptr;
    slotShowInfo();
}

void FamilyWidget::slotDetachChart()
{
    disconnect(chart, &FloatingWidget::detached, this, &FamilyWidget::slotDetachChart);
    uniBlock = reinterpret_cast<ChartWidget *>(chart)->currentBlock();
    chart = nullptr;
    slotShowInfo();
}

void FamilyWidget::updateButtons()
{
    // the page was chosen by something else than the bar: the bar follows, and says nothing
    const QSignalBlocker blocker(tabBar);
    tabBar->setCurrentIndex(qMax(0, int(tabPages.indexOf(int(currentPage)))));
}

#include "moc_familywidget.cpp"
