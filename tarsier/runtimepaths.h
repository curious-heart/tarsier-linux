#pragma once

#include <QCoreApplication>
#include <QDir>

// 所有相对路径共用可执行文件目录，包括配置、恢复记录和 SDK。
inline bool setRuntimeDirectory()
{
    const QString root = QCoreApplication::applicationDirPath();
    return !root.isEmpty() && QDir::setCurrent(root);
}
