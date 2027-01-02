#pragma once

#include "../Preprocess.h"

#include <QString>
#include <QStringList>

#include <memory>

class Helper : public PreprocessListener
{
public:
    ~Helper() override;
};

QStringList availableHelpers();
std::unique_ptr<Helper> createHelper(const QString &name);
