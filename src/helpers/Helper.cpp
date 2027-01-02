#include "Helper.h"

#include "SkyrimHelper.h"

Helper::~Helper() = default;

QStringList availableHelpers()
{
    return {QStringLiteral("Skyrim")};
}

std::unique_ptr<Helper> createHelper(const QString &name)
{
    if (name.compare(QLatin1String("Skyrim"), Qt::CaseInsensitive) == 0)
        return std::make_unique<SkyrimHelper>();
    return nullptr;
}
