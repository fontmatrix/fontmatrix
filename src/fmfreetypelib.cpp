/*
    SPDX-FileCopyrightText: 2010 Pierre Marchand <pierre@oep-h.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "fmfreetypelib.h"
#include "fontmatrix_debug.h"

#include <KLocalizedString>
#include <QDebug>
#include <QFile>
#include <QMutexLocker>
#include <QThread>

#include <limits>
#include <memory>

FMFreetypeLib *FMFreetypeLib::instance = nullptr;

namespace
{
QFile *streamFile(FT_Stream stream)
{
    return static_cast<QFile *>(stream->descriptor.pointer);
}

// FT_Stream_IoFunc: with a count it reads and returns the number of bytes
// read; without one it only seeks and returns non-zero when that fails.
unsigned long streamRead(FT_Stream stream, unsigned long offset, unsigned char *buffer, unsigned long count)
{
    // QFile seeks past the end of a file without complaint; FreeType expects
    // that to fail, as it does in its own stdio stream.
    if (count == 0 && offset > stream->size)
        return 1;
    QFile *file = streamFile(stream);
    if (!file->seek(static_cast<qint64>(offset)))
        return count ? 0 : 1;
    if (count == 0)
        return 0;
    const qint64 got = file->read(reinterpret_cast<char *>(buffer), static_cast<qint64>(count));
    return got > 0 ? static_cast<unsigned long>(got) : 0;
}

// Called by FreeType once: from FT_Done_Face(), or from FT_Open_Face() when
// it fails. FreeType does not touch a stream of ours after that.
void streamClose(FT_Stream stream)
{
    delete streamFile(stream);
    delete stream;
}
}

FMFreetypeLib::FMFreetypeLib(QObject *parent)
    : QObject(parent)
{
    FT_Library theLibrary;
    FT_Init_FreeType(&theLibrary);
    libraries.insert(thread(), theLibrary);
    qCDebug(FONTMATRIX_LOG) << "FT_Library" << theLibrary << thread();
    mutex = new QMutex;
}

FMFreetypeLib *FMFreetypeLib::that()
{
    if (nullptr == instance)
        instance = new FMFreetypeLib;
    return instance;
}

FT_Library FMFreetypeLib::lib(QThread *t)
{
    //	return that()->libraries.value(that()->thread());
    QMutexLocker lock(that()->mutex);
    if (that()->libraries.contains(t))
        return that()->libraries.value(t);

    FTLibFactory ff;
    ff.moveToThread(t);
    that()->libraries.insert(t, ff.createLib());
    connect(t, &QThread::finished, that(), &FMFreetypeLib::releaseLibrary);
    return that()->libraries.value(t);
}

FT_Error FMFreetypeLib::openFace(FT_Library library, const QString &path, FT_Long index, FT_Face *face, QString *why)
{
    auto file = std::make_unique<QFile>(path);
    if (!file->open(QIODevice::ReadOnly)) {
        if (why)
            *why = file->errorString();
        return FT_Err_Cannot_Open_Resource;
    }
    // FreeType counts in unsigned long, which has 32 bits on Windows
    const qint64 size = file->size();
    if (size <= 0 || static_cast<quint64>(size) > std::numeric_limits<unsigned long>::max()) {
        if (why)
            *why = size <= 0 ? i18nc("@info why a font file cannot be opened", "The file is empty.")
                             : i18nc("@info why a font file cannot be opened", "The file is too large.");
        return FT_Err_Cannot_Open_Stream;
    }

    auto *stream = new FT_StreamRec{};
    stream->size = static_cast<unsigned long>(size);
    stream->descriptor.pointer = file.release();
    stream->read = streamRead;
    stream->close = streamClose;

    FT_Open_Args args{};
    args.flags = FT_OPEN_STREAM;
    args.stream = stream;
    const FT_Error error = FT_Open_Face(library, &args, index, face);
    if (error && why)
        *why = errorText(error);
    return error;
}

QString FMFreetypeLib::errorText(FT_Error error)
{
    switch (error) {
    case FT_Err_Ok:
        return {};
    case FT_Err_Unknown_File_Format:
        return i18nc("@info why a font file cannot be opened", "This is not a font file, or its format is not supported.");
    case FT_Err_Invalid_File_Format:
    case FT_Err_Invalid_Table:
    case FT_Err_Invalid_Offset:
    case FT_Err_Table_Missing:
    case FT_Err_Invalid_Stream_Operation:
    case FT_Err_Invalid_Stream_Read:
    case FT_Err_Invalid_Stream_Seek:
    case FT_Err_Invalid_Stream_Skip:
    case FT_Err_Invalid_Frame_Operation:
    case FT_Err_Invalid_Frame_Read:
        return i18nc("@info why a font file cannot be opened", "The file is damaged or incomplete.");
    case FT_Err_Cannot_Open_Resource:
    case FT_Err_Cannot_Open_Stream:
        return i18nc("@info why a font file cannot be opened", "The file cannot be read.");
    case FT_Err_Out_Of_Memory:
        return i18nc("@info why a font file cannot be opened", "There is not enough memory to open the file.");
    default:
        return i18nc("@info why a font file cannot be opened; %1 is an error number", "FreeType cannot open the file (error %1).", error);
    }
}

void FMFreetypeLib::releaseLibrary()
{
    if (sender()) {
        auto t(reinterpret_cast<QThread *>(sender()));
        if (t && libraries.contains(t)) {
            FT_Done_FreeType(libraries.value(t));
            libraries.remove(t);
        }
    }
}

#include "moc_fmfreetypelib.cpp"
