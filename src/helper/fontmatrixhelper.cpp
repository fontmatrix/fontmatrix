/*
    SPDX-FileCopyrightText: 2026 Blagovest Petrov <blagovest@petrovs.info>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "fontmatrixhelper.h"
#include "fontmatrixsystemfonts.h"

#include <KAuth/HelperSupport>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

#include <cstdlib>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
/// a file name and nothing more: no directory, no dot entries
bool isPlainName(const QString &name)
{
    return !name.isEmpty() && name.size() <= 255 && !name.contains(QLatin1Char('/')) && name != QLatin1String(".") && name != QLatin1String("..");
}

/**
 * The caller's identity instead of root's, for as long as the object lives:
 * what is opened meanwhile is what the caller may open, with every directory
 * and link on the way judged by the kernel.
 */
class AsCaller
{
public:
    explicit AsCaller(uid_t uid)
        : m_uid(geteuid())
        , m_gid(getegid())
        , m_groups(qMax(0, getgroups(0, nullptr)))
    {
        if (getgroups(int(m_groups.size()), m_groups.data()) != int(m_groups.size()))
            return;
        m_saved = true;
        const struct passwd *user = getpwuid(uid);
        m_active = user && initgroups(user->pw_name, user->pw_gid) == 0 && setegid(user->pw_gid) == 0 && seteuid(uid) == 0;
    }
    ~AsCaller()
    {
        // root again, or nothing more: the helper must not go on as somebody in between
        if (!m_saved)
            return;
        if (seteuid(m_uid) != 0 || setegid(m_gid) != 0 || setgroups(size_t(m_groups.size()), m_groups.constData()) != 0)
            _exit(EXIT_FAILURE);
    }
    Q_DISABLE_COPY_MOVE(AsCaller)

    bool isActive() const
    {
        return m_active;
    }

private:
    const uid_t m_uid;
    const gid_t m_gid;
    QList<gid_t> m_groups;
    bool m_saved = false;
    bool m_active = false;
};

/**
 * The font to copy, opened once and as the caller: a regular file that
 * everybody may read, which a font for everybody has to be anyway. The
 * descriptor is what gets checked and what gets copied, so the path cannot
 * come to name another file in between. -1 when it is not such a file.
 */
int openSource(const QString &path, uid_t caller)
{
    if (!path.startsWith(QLatin1Char('/')))
        return -1;
    int fd = -1;
    {
        const AsCaller identity(caller);
        if (identity.isActive())
            fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC | O_NOCTTY | O_NONBLOCK);
    }
    if (fd < 0)
        return -1;
    struct stat st;
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || !(st.st_mode & S_IROTH)) {
        ::close(fd);
        return -1;
    }
    return fd;
}

/// what the descriptor holds, as a new file; the descriptor is closed either way
bool copyTo(int fd, const QString &target)
{
    QFile in;
    if (!in.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return false;
    }
    QSaveFile out(target);
    if (!out.open(QIODevice::WriteOnly))
        return false;
    char buffer[65536];
    qint64 got = 0;
    while ((got = in.read(buffer, sizeof(buffer))) > 0) {
        if (out.write(buffer, got) != got)
            return false;
    }
    return got == 0 && out.commit();
}

/// fontconfig's cache of the directory, so that the first application does not scan it
void refreshCache()
{
    const QString fcCache(QStandardPaths::findExecutable(QStringLiteral("fc-cache")));
    if (fcCache.isEmpty())
        return;
    QProcess::execute(fcCache, {QStringLiteral("-f"), FontmatrixSystemFonts::Directory});
}

KAuth::ActionReply failure(const QString &description)
{
    KAuth::ActionReply reply(KAuth::ActionReply::HelperErrorReply());
    reply.setErrorDescription(description);
    return reply;
}
}

KAuth::ActionReply FontmatrixHelper::activate(const QVariantMap &args)
{
    const QStringList sources(args.value(QStringLiteral("sources")).toStringList());
    const QStringList names(args.value(QStringLiteral("names")).toStringList());
    if (sources.isEmpty() || sources.size() != names.size())
        return failure(QStringLiteral("activate: sources and names do not match"));

    QDir dir(FontmatrixSystemFonts::Directory);
    if (!dir.exists() && !dir.mkpath(dir.absolutePath()))
        return failure(QStringLiteral("cannot create ") + dir.absolutePath());

    // whose files these are to read: without that nothing is copied
    const int caller = KAuth::HelperSupport::callerUid();
    if (caller < 0)
        return failure(QStringLiteral("activate: the caller is not known"));

    QStringList copied;
    QStringList failed;
    for (int i = 0; i < sources.size(); ++i) {
        const QString name(names.at(i));
        const int fd = isPlainName(name) ? openSource(sources.at(i), uid_t(caller)) : -1;
        if (fd < 0) {
            failed << name;
            continue;
        }
        const QString target(dir.absoluteFilePath(name));
        bool there = QFileInfo::exists(target);
        if (there)
            ::close(fd);
        else
            there = copyTo(fd, target);
        if (there) {
            QFile::setPermissions(target, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
            copied << name;
        } else {
            failed << name;
        }
    }
    if (!copied.isEmpty())
        refreshCache();

    KAuth::ActionReply reply(KAuth::ActionReply::SuccessReply());
    reply.addData(QStringLiteral("copied"), copied);
    reply.addData(QStringLiteral("failed"), failed);
    return reply;
}

KAuth::ActionReply FontmatrixHelper::deactivate(const QVariantMap &args)
{
    const QStringList names(args.value(QStringLiteral("names")).toStringList());
    if (names.isEmpty())
        return failure(QStringLiteral("deactivate: nothing named"));

    const QDir dir(FontmatrixSystemFonts::Directory);
    QStringList removed;
    QStringList failed;
    for (const QString &name : names) {
        if (!isPlainName(name)) {
            failed << name;
            continue;
        }
        const QString target(dir.absoluteFilePath(name));
        if (!QFileInfo::exists(target) || QFile::remove(target))
            removed << name;
        else
            failed << name;
    }
    if (!removed.isEmpty())
        refreshCache();

    KAuth::ActionReply reply(KAuth::ActionReply::SuccessReply());
    reply.addData(QStringLiteral("removed"), removed);
    reply.addData(QStringLiteral("failed"), failed);
    return reply;
}

KAuth::ActionReply FontmatrixHelper::rejects(const QVariantMap &args)
{
    QStringList files;
    const QStringList given(args.value(QStringLiteral("files")).toStringList());
    for (const QString &file : given) {
        // a font of the system, not anything: an absolute path to a file that is there
        if (file.startsWith(QLatin1Char('/')) && QFileInfo(file).isFile())
            files << file;
    }
    files.sort();

    const QString path(FontmatrixSystemFonts::RejectsFile);
    if (files.isEmpty()) {
        if (QFileInfo::exists(path) && !QFile::remove(path))
            return failure(QStringLiteral("cannot remove ") + path);
        return KAuth::ActionReply::SuccessReply();
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);
    const QByteArray content(FontmatrixSystemFonts::rejectsDocument(files));
    if (!out.open(QIODevice::WriteOnly) || out.write(content) != content.size() || !out.commit())
        return failure(QStringLiteral("cannot write ") + path + QStringLiteral(": ") + out.errorString());
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
    return KAuth::ActionReply::SuccessReply();
}

KAUTH_HELPER_MAIN("org.fontmatrix", FontmatrixHelper)

#include "moc_fontmatrixhelper.cpp"
