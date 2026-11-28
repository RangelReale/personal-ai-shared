#pragma once

#include <QLoggingCategory>

namespace shared::update_check {
// Failures go here, never to the user. Turn on with QT_LOGGING_RULES="shared.update_check=true".
Q_DECLARE_LOGGING_CATEGORY(lcUpdateCheck)
}  // namespace shared::update_check
