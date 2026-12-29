/*
    SPDX-FileCopyrightText: 2010 Pierre Marchand <pierre@oep-h.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef FMFREETYPELIB_H
#define FMFREETYPELIB_H

#include <ft2build.h>
#include FT_FREETYPE_H

#include <QMap>
#include <QMutex>
#include <QObject>
#include <QString>

class FMFreetypeLib : public QObject
{
    Q_OBJECT

    static FMFreetypeLib *instance;
    static FMFreetypeLib *that();
    explicit FMFreetypeLib(QObject *parent = nullptr);

    QMap<QThread *, FT_Library> libraries;
    QMutex *mutex = nullptr;

    class FTLibFactory : public QObject
    {
    public:
        FT_Library createLib()
        {
            FT_Library theLibrary;
            FT_Init_FreeType(&theLibrary);
            return theLibrary;
        }
    };

public:
    static FT_Library lib(QThread *t);

    /**
     * Opens face @p index of the font file @p path, like FT_New_Face().
     *
     * FT_New_Face() hands its 8-bit path to fopen(), and on Windows that is a
     * path in the ANSI code page: a folder named "Ænigma Fonts" or "仮想 刹那"
     * cannot be opened that way, whatever the encoding. Here the file is read
     * through QFile, which takes the path as Unicode on every platform. The
     * file stays open until FT_Done_Face().
     *
     * When the face cannot be opened and @p why is given, it receives the
     * reason as a sentence for the user.
     */
    static FT_Error openFace(FT_Library library, const QString &path, FT_Long index, FT_Face *face, QString *why = nullptr);

    /** What a FreeType error means for somebody who wanted to open a font file. */
    static QString errorText(FT_Error error);

private Q_SLOTS:
    void releaseLibrary();
};

#endif // FMFREETYPELIB_H
