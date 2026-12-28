// Tickora — AGPL-3.0
#pragma once
#include <QStringList>

class QWidget;

namespace tickora::ui {

/// Checks a visible page for layout problems a person would notice: sideways scrolling,
/// clipped button text, controls that keyboard users cannot reach, and tiny text.
/// Returns one line per problem; empty means the page passed.
QStringList auditPage(QWidget* root, const QString& pageName);

} // namespace tickora::ui
