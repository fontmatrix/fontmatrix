/*
    SPDX-FileCopyrightText: 2007 Pierre Marchand <pierre@oep-h.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef FMPREVIEWLIST_H
#define FMPREVIEWLIST_H

#include <QAbstractListModel>
#include <QCache>
#include <QIconEngine>
#include <QListView>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPoint>
#include <QStyledItemDelegate>

class FMPreviewView;
class FontItem;
class MainViewWidget;
class QListView;

// Rather than fighting against Qt to not resize our icons, draw them ourselves.
class FMPreviewIconEngine : public QIconEngine
{
public:
    FMPreviewIconEngine();
    ~FMPreviewIconEngine() override;
    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override;
    void addPixmap(const QPixmap &pixmap, QIcon::Mode mode, QIcon::State state) override;
    [[nodiscard]] QIconEngine *clone() const override;

private:
    // only clone() copies an engine
    FMPreviewIconEngine(const FMPreviewIconEngine &) = default;
    FMPreviewIconEngine &operator=(const FMPreviewIconEngine &) = delete;

    QPixmap m_p;
    static QVector<QRgb> m_selPalette;
    static QRgb m_selFrom;
    static QRgb m_selTo;
    static void ensureSelPalette();

    QVector<QRgb> actualSelPalette(const QVector<QRgb> &orig);
};

/**
 * Draws a font of the list as a tile: the preview, under it the name in the font of the
 * interface (Preview/Subtitled), and a check box that tells whether the font is activated
 * and changes that. The box of a font that is not activated shows under the pointer only.
 */
class FMPreviewDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    explicit FMPreviewDelegate(FMPreviewView *view);
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    /// the height the name takes under the preview, 0 without names
    [[nodiscard]] static int captionHeight();

protected:
    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index) override;

private:
    FMPreviewView *m_view = nullptr;
    [[nodiscard]] static QRect tileRect(const QStyleOptionViewItem &option);
    [[nodiscard]] QRect checkRect(const QStyleOptionViewItem &option) const;
};

class FMPreviewView : public QListView
{
    Q_OBJECT
public:
    explicit FMPreviewView(QWidget *parent = nullptr);
    ~FMPreviewView() override = default;
    [[nodiscard]] int getUsedWidth() const
    {
        return usedWidth;
    }
    /// what one font takes in the view, margins included
    [[nodiscard]] QSize cellSize() const
    {
        return m_cellSize;
    }
    /// n = 1 for a single column (a list), any other number for as many columns as fit
    void setNumCol(int n);
    bool moveTo(const QString &fname); // fname can be the begining of a fancy name

protected:
    void resizeEvent(QResizeEvent *event) override;
    QPoint startDragPoint;
    bool dragFlag;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    /// sizes the cells for the width of the view and the number of columns
    void fitColumns();
    /// the size of the previews, their text or the names under them changed
    void previewChanged();
    int usedWidth = 0;
    int columns;
    QSize m_cellSize;

public Q_SLOTS:
    void updateLayout();

public:
    void setCurrentFont(const QString &name);

Q_SIGNALS:
    void widthChanged(int);
    void keyPressed(QString);
};

class FMPreviewModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum PreviewItemRole {
        PathRole = Qt::UserRole + 1,
        InstanceRole, ///< the named instance of a variable font the row shows, -1 for the font itself
        CaptionRole ///< the name to write under the preview, in the font of the interface
    };

    FMPreviewModel(QObject *pa, FMPreviewView *wPa, QList<FontItem *> db = QList<FontItem *>());
    // returns a preview
    [[nodiscard]] QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    /// Qt::CheckStateRole activates and deactivates the font of the row, or its whole family
    bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;
    // returns flags for items
    [[nodiscard]] Qt::ItemFlags flags(const QModelIndex &index) const override;
    // returns the number of items
    [[nodiscard]] int rowCount(const QModelIndex &parent) const override;

    void resetBase(QList<FontItem *> db);
    QList<FontItem *> getBase();

    void setFamilyMode(bool f)
    {
        familyMode = f;
    }
    void setSpecString(const QString &s)
    {
        specString = s;
    }

    [[nodiscard]] bool getFamilyMode() const
    {
        return familyMode;
    }

    /// a variable font is shown as its named instances, one row each (the family view)
    void setInstanceMode(bool i)
    {
        instanceMode = i;
    }
    /// the row of the font, at the named instance when it has rows for them
    [[nodiscard]] QModelIndex indexOf(FontItem *font, int instance) const;

private:
    FMPreviewView *m_view = nullptr;
    QList<FontItem *> base;
    QString specString;
    QString styleTooltipName;
    QString styleTooltipTags;
    QString styleTooltipPath;
    bool familyMode;
    bool instanceMode = false;
    struct Row {
        FontItem *font = nullptr;
        int instance = -1;
    };
    QList<Row> rows; ///< in instance mode, what each row shows
    /// the font of a row, and the named instance the row shows of it (-1 for none)
    [[nodiscard]] FontItem *fontAt(int row, int *instanceIndex = nullptr) const;
    /// the fonts the check box of a row stands for
    [[nodiscard]] QList<FontItem *> checkedFonts(FontItem *font) const;
    /// the previews drawn so far: a tile is painted again whenever the pointer crosses it
    mutable QCache<QString, QPixmap> m_previews;

Q_SIGNALS:
    /// a check box of the list activated or deactivated fonts
    void activationChanged();

public Q_SLOTS:
    void dataChanged();
};

#endif
