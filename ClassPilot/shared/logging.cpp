#include "logging.h"

#include <QCoreApplication>
#include <QLoggingCategory>

void initializeLogging(const char *applicationName)
{
    QCoreApplication::setApplicationName(QString::fromLatin1(applicationName));
    QCoreApplication::setOrganizationName(QStringLiteral("ClassPilot"));
    qSetMessagePattern(QStringLiteral(
        "[%{time yyyy-MM-dd hh:mm:ss.zzz}] [%{appname}] [%{type}] [%{category}] %{message}"));
}
