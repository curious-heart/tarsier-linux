#pragma once
#include <QFile>
#include <fcntl.h>
#include <unistd.h>
#include <cstdlib>

static QString createPty(QFile &master)
{
    const int fd = posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0)
        return {};
    if (!master.open(fd, QIODevice::ReadWrite, QFileDevice::AutoCloseHandle))
    {
        ::close(fd);
        return {};
    }
    if (grantpt(fd) || unlockpt(fd))
        return {};
    return QString::fromLocal8Bit(ptsname(fd));
}
