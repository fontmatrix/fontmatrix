/*
    SPDX-FileCopyrightText: 2007 Pierre Marchand <pierre@oep-h.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "importedfontsdialog.h"
#include "typotek.h"

#include <KColorScheme>
#include <KLocalizedString>
#include <KMessageBox>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QListWidgetItem>
#include <QLocale>
#include <QStandardPaths>

#include <algorithm>

ImportedFontsDialog::ImportedFontsDialog(QWidget *parent, const QList<ImportedFont> &fonts)
    : QDialog(parent)
    , m_fonts(fonts)
{
    setupUi(this);

    // What went wrong comes first, then the fonts by name
    std::stable_sort(m_fonts.begin(), m_fonts.end(), [](const ImportedFont &a, const ImportedFont &b) {
        if (a.imported() != b.imported())
            return !a.imported();
        if (a.imported())
            return a.name.localeAwareCompare(b.name) < 0;
        return a.path.localeAwareCompare(b.path) < 0;
    });

    const QBrush failedBrush = KColorScheme(QPalette::Active, KColorScheme::View).foreground(KColorScheme::NegativeText);
    for (const ImportedFont &font : std::as_const(m_fonts)) {
        auto *it = new QListWidgetItem;
        if (font.imported()) {
            it->setText(font.name);
        } else {
            it->setText(i18nc("@item:inlistbox %1 is a file name, %2 a sentence that says why the file was not imported",
                              "%1 — not imported. %2",
                              QFileInfo(font.path).fileName(),
                              font.error));
            it->setForeground(failedBrush);
        }
        it->setToolTip(QDir::toNativeSeparators(font.path));
        fontList->addItem(it);
    }

    const int imported = importedCount(m_fonts);
    const int failed = int(m_fonts.count()) - imported;
    label->setText(failed == 0 ? i18nc("@label", "Fonts imported: %1", imported) : i18nc("@label", "Fonts imported: %1, not imported: %2", imported, failed));
    btnSaveLog->setIcon(QIcon::fromTheme(QStringLiteral("document-save")));
    dontShowBox->setChecked(false);

    connect(dontShowBox, &QCheckBox::toggled, typotek::getInstance(), &typotek::setImportedFontsHidden);
    connect(btnSaveLog, &QPushButton::clicked, this, &ImportedFontsDialog::saveLog);
}

ImportedFontsDialog::~ImportedFontsDialog()
{
    disconnect(dontShowBox, &QCheckBox::toggled, typotek::getInstance(), &typotek::setImportedFontsHidden);
}

int ImportedFontsDialog::importedCount(const QList<ImportedFont> &fonts)
{
    return int(std::count_if(fonts.cbegin(), fonts.cend(), [](const ImportedFont &font) {
        return font.imported();
    }));
}

QString ImportedFontsDialog::logText(const QList<ImportedFont> &fonts)
{
    const int imported = importedCount(fonts);
    const int failed = int(fonts.count()) - imported;
    const QLatin1Char newLine('\n');

    QString text = i18nc("@info first line of the import log, %1 is a date and time",
                         "Fontmatrix import log, %1",
                         QLocale().toString(QDateTime::currentDateTime(), QLocale::ShortFormat))
        + newLine + i18nc("@info", "Fonts imported: %1, not imported: %2", imported, failed) + newLine;

    const auto section = [&](bool wanted, const QString &title) {
        text += newLine + title + newLine;
        for (const ImportedFont &font : fonts) {
            if (font.imported() == wanted)
                text += QDir::toNativeSeparators(font.path) + QLatin1Char('\t') + (wanted ? font.name : font.error) + newLine;
        }
    };
    if (failed > 0)
        section(false, i18nc("@info heading in the import log, a list of files follows", "Not imported:"));
    if (imported > 0)
        section(true, i18nc("@info heading in the import log, a list of files follows", "Imported:"));
    return text;
}

void ImportedFontsDialog::saveLog()
{
    const QString suggested = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QLatin1String("/fontmatrix-import-")
        + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd-HHmm")) + QLatin1String(".txt");
    const QString fileName = QFileDialog::getSaveFileName(this,
                                                          i18nc("@title:window", "Save Import Log"),
                                                          suggested,
                                                          QStringLiteral("%1 (*.txt)").arg(i18nc("@item:inlistbox file type filter", "Text Files")));
    if (fileName.isEmpty())
        return;

    // QFile and not QSaveFile: in a Flatpak the portal hands out one writable
    // file, not a folder to put a temporary file in.
    QFile file(fileName);
    const QByteArray log = logText(m_fonts).toUtf8();
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(log) != log.size() || !file.flush()) {
        KMessageBox::error(this,
                           xi18nc("@info", "The log could not be saved as <filename>%1</filename>.<nl/>%2", fileName, file.errorString()),
                           i18nc("@title:window", "Save Import Log"));
    }
}
