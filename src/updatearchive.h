#pragma once

#include <QString>

namespace Updates {
// Run in a worker after checking the download hash. On success the new
// installation is staged under stageDir/DroidPulse and no code has been run.
QString unpack(const QString &archivePath, const QString &stageDir, const QString &version);
}
