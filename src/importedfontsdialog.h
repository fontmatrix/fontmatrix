/*
    SPDX-FileCopyrightText: 2007 Pierre Marchand <pierre@oep-h.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef IMPORTEDFONTSDIALOG_H
#define IMPORTEDFONTSDIALOG_H

#include <QDialog>
#include <QList>
#include <QString>
#include <QWidget>
#include <ui_importedfonts.h>

/** What became of one file that was to be imported. */
struct ImportedFont {
    QString path;
    QString name; ///< the name of the font; empty when the file was not imported
    QString error; ///< why it was not imported, as a sentence for the user

    [[nodiscard]] bool imported() const
    {
        return !name.isEmpty();
    }
};

/**
    Shows what an import did, file by file, and saves that as a text file.

    @author Pierre Marchand <pierre@oep-h.com>
*/
class ImportedFontsDialog : public QDialog, private Ui::ImportedFonts
{
public:
    ImportedFontsDialog(QWidget *parent, const QList<ImportedFont> &fonts);

    ~ImportedFontsDialog() override;

    /** How many of @p fonts were imported. */
    static int importedCount(const QList<ImportedFont> &fonts);

    /** The log as it is saved: a header, then one line per file, the path and a tab before the name or the reason. */
    static QString logText(const QList<ImportedFont> &fonts);

private:
    void saveLog();

    QList<ImportedFont> m_fonts;
};

#endif
