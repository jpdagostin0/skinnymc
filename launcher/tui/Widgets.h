// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QString>

#include <functional>
#include <initializer_list>

#include <Tui/ZDialog.h>
#include <Tui/ZHBoxLayout.h>
#include <Tui/ZLabel.h>
#include <Tui/ZListView.h>

#include <QHash>

/// Small helpers shared by the terminal interface's dialogs.
namespace Widgets {

/// The root widget above \a widget. Dialogs go there: a dialog inside another one breaks focus handling when the
/// outer one closes first.
Tui::ZWidget* root(Tui::ZWidget* widget);

/// A dialog with the widget made by \a content and OK / Cancel; OK passes that widget to \a accepted.
void dialog(Tui::ZWidget* parent,
            const QString& title,
            const std::function<Tui::ZWidget*(Tui::ZDialog*)>& content,
            std::function<void(Tui::ZWidget*)> accepted);

/// Asks \a question; \a yes runs on OK.
void confirm(Tui::ZWidget* parent, const QString& title, const QString& question, std::function<void()> yes);

/// Widgets side by side, one cell apart.
Tui::ZHBoxLayout* row(std::initializer_list<Tui::ZWidget*> widgets);

/// A label whose <m>mnemonic</m> (Alt + letter) focuses \a buddy.
Tui::ZLabel* label(Tui::ZWidget* parent, const QString& markup, Tui::ZWidget* buddy);

/// A dialog's usual setup: closes with Esc, deleted when closed, sized to its contents and centred.
void setupDialog(Tui::ZDialog* dialog, const QString& title);

/// A list that also answers single keys (like "i" for install) while it has focus. Key names are the typed text,
/// or "Delete" / "Space".
class KeyListView : public Tui::ZListView {
   public:
    using Tui::ZListView::ZListView;
    void onKey(const QString& key, std::function<void()> run) { m_keys.insert(key, std::move(run)); }

   protected:
    void keyEvent(Tui::ZKeyEvent* event) override;

   private:
    QHash<QString, std::function<void()>> m_keys;
};

}  // namespace Widgets
