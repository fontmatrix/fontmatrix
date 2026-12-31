/*
    SPDX-FileCopyrightText: 2007 Pierre Marchand <pierre@oep-h.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef MAINVIEWWIDGET_H
#define MAINVIEWWIDGET_H

#include <ui_mainview.h>

#include <QIcon>
#include <QStringList>

class QLabel;
class QPushButton;
class QGraphicsScene;
class typotek;
class FontItem;
class QTextEdit;
class QGridLayout;
class QTimer;
class QTreeWidgetItem;
class QGraphicsRectItem;
class QButtonGroup;
struct OTFSet;
class FMLayout;
class FMPreviewModel;

/**
MainViewWidget inherits from an ui designed.

    @author Pierre Marchand <pierre@oep-h.com>
*/
class MainViewWidget : public QWidget, private Ui::MainView
{
    Q_OBJECT

public:
    explicit MainViewWidget(QWidget *parent);

    ~MainViewWidget() override;

private:
    QStringList ord;
    QStringList fields;
    typotek *typo = nullptr;
    QString faceIndex;
    QString lastIndex;
    //		QList<FontItem*> currentFonts; *moved to FMFontDB*
    QList<FontItem *> orderedCurrentFonts;
    //		QString sampleText;
    QGridLayout *tagLayout = nullptr;
    QString currentOrdering;
    FontItem *theVeryFont = nullptr;
    bool fontsetHasChanged;
    bool activateByFamilyOnly;
    bool m_forceReloadSelection;

    void doConnect();
    void disConnect();
    void allActivation(bool act);
    void activation(QList<FontItem *> fit, bool act);

    QString curItemName;

    bool renderingLock = false;

    QIcon iconPS1;
    QIcon iconTTF;
    QIcon iconOTF;

    FMPreviewModel *previewModel = nullptr;

    /// the pause after the last key in the search field before the list follows
    QTimer *searchTimer = nullptr;
    /// what the list says when it has nothing to show, over the list
    QWidget *emptyState = nullptr;
    QLabel *emptyLabel = nullptr;
    QPushButton *emptyButton = nullptr;
    bool emptyCollection = false; ///< the button of emptyState imports, it does not clear
    /// shows emptyState, or hides it, after the list changed
    void updateEmptyState();
    void placeEmptyState();
    /// the hint a new profile starts with, above the list
    void showWelcome();
    /// shows the fonts whose name holds every word of the search field; all of them for an empty one
    void search();
    /// a letter or a digit typed in the list is the start of a new search
    void searchFromList(const QString &text);
    /// gives the list the keyboard, with a current font if there is one to have
    void focusList();

public Q_SLOTS:
    void slotFontDbChanged();
    bool slotFontSelectedByName(const QString &fname);
    void slotPreviewUpdateSize(int w);
    void slotShowFamily(const QModelIndex &familyIdx);
    void slotQuitFamily();
    void slotActivateAll();

public:
    void slotOrderingChanged(QString s);
    void slotDesactivateAll();
    void slotRemoveCurrentItem();

Q_SIGNALS:
    void faceChanged();
    void listChanged();

public:
    QString defaultOrd()
    {
        return ord.at(0);
    }
    QList<FontItem *> curFonts();
    void setCurFonts(QList<FontItem *> flist);
    /// shows the list of fonts and puts the cursor in its search field
    void focusSearch();
    /// the font list as one column of full width, or as the grid of tiles
    void setFontsAsList(bool list);
    FontItem *selectedFont()
    {
        return theVeryFont;
    }
    // The selected font or, in the list, the one of the highlighted tile
    FontItem *selectedOrCurrentFont();

    QString sampleName();
    //		void displayWelcomeMessage();

    void addFilterToCrumb(QString filter);
    void setCrumb(QString text = QString());

    void saveSplitterState();
    void restoreSplitterState();

    void forceReloadSelection();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
};

#endif
