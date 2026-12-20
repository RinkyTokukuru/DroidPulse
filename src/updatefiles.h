#pragma once

#include <QString>
#include <functional>

namespace Updates {
// Run before handing control to the new executable, while the UI can still
// report a modified installation or a conflicting user file.
QString checkFiles(const QString &target, const QString &stage);
// Called by the staged helper after the previous instance has exited.
// The caller owns stage and must preserve it if rollback fails.
QString replaceFiles(const QString &target, const QString &stage, const std::function<bool()> &restart);
}
