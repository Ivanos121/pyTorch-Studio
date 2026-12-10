#ifndef LAUNCH_MODES_H
#define LAUNCH_MODES_H

#include <QString>

namespace StudioRunMode {
inline const QString Key       = QStringLiteral("Execution/ActiveMode");
inline const QString Train     = QStringLiteral("train");
inline const QString Execute   = QStringLiteral("execute");
inline const QString Debug     = QStringLiteral("debug");
}

#endif // LAUNCH_MODES_H