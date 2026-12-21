// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QIcon>

class QWidget;

namespace Icons {
/// Looks up a launcher icon: Material icons come from the SVG atlas, tinted to match the palette;
/// logos come from their own files; anything else falls back to the system icon theme.
QIcon get(const QString& name);

/// Gives every action under \a root that has an "iconName" property (set in .ui files) its launcher icon.
void applyTo(QWidget* root);
}  // namespace Icons
