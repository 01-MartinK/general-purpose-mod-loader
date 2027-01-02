#pragma once

#include <QString>

struct Configuration
{
    QString name;
    QString value;
    QString gamePath;
    QString helper{};

    // Lowercases the name and replaces spaces with underscores.
    static QString valueFromName(const QString &name);

    // The value is used as a folder name, so it must be safe on every platform.
    static bool isValidValue(const QString &value);
};
