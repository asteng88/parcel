#pragma once

#include <QStringList>

namespace Cli {

// Returns true when arguments request a headless CLI command instead of the GUI.
bool isCliCommand(const QStringList &args);

// Runs the CLI command and returns a process exit code (0 on success, 1 on error).
int run(const QStringList &args);

} // namespace Cli
