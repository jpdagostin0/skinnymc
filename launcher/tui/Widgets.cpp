// SPDX-License-Identifier: GPL-3.0-only
#include "tui/Widgets.h"

#include <QObject>

#include <Tui/ZButton.h>
#include <Tui/ZEvent.h>
#include <Tui/ZVBoxLayout.h>

namespace Widgets {

Tui::ZWidget* root(Tui::ZWidget* widget)
{
    while (widget->parentWidget()) {
        widget = widget->parentWidget();
    }
    return widget;
}

void setupDialog(Tui::ZDialog* dialog, const QString& title)
{
    dialog->setOptions(Tui::ZWindow::CloseOption | Tui::ZWindow::DeleteOnClose | Tui::ZWindow::AutomaticOption);
    dialog->setDefaultPlacement(Tui::AlignCenter);
    dialog->setWindowTitle(title);
    dialog->setContentsMargins({ 1, 1, 1, 1 });
}

void dialog(Tui::ZWidget* parent,
            const QString& title,
            const std::function<Tui::ZWidget*(Tui::ZDialog*)>& content,
            std::function<void(Tui::ZWidget*)> accepted)
{
    auto* dialog = new Tui::ZDialog(root(parent));
    setupDialog(dialog, title);
    auto* ok = new Tui::ZButton(QObject::tr("OK"), dialog);
    ok->setDefault(true);
    auto* cancel = new Tui::ZButton(QObject::tr("Cancel"), dialog);
    auto* buttons = row({ ok, cancel });
    auto* layout = new Tui::ZVBoxLayout();
    layout->setSpacing(1);
    auto* widget = content(dialog);
    layout->addWidget(widget);
    layout->add(buttons);
    dialog->setLayout(layout);
    (widget->focusPolicy() == Tui::NoFocus ? static_cast<Tui::ZWidget*>(ok) : widget)->setFocus();
    QObject::connect(ok, &Tui::ZButton::clicked, dialog, [dialog, widget, accepted = std::move(accepted)] {
        accepted(widget);
        dialog->close();
    });
    QObject::connect(cancel, &Tui::ZButton::clicked, dialog, &Tui::ZDialog::reject);
}

void confirm(Tui::ZWidget* parent, const QString& title, const QString& question, std::function<void()> yes)
{
    dialog(parent, title, [question](Tui::ZDialog* d) { return new Tui::ZLabel(question, d); }, [yes = std::move(yes)](Tui::ZWidget*) { yes(); });
}

Tui::ZHBoxLayout* row(std::initializer_list<Tui::ZWidget*> widgets)
{
    auto* layout = new Tui::ZHBoxLayout();
    layout->setSpacing(1);
    for (auto* widget : widgets) {
        layout->addWidget(widget);
    }
    return layout;
}

Tui::ZLabel* label(Tui::ZWidget* parent, const QString& markup, Tui::ZWidget* buddy)
{
    auto* label = new Tui::ZLabel(Tui::withMarkup, markup, parent);
    label->setBuddy(buddy);
    return label;
}

void KeyListView::keyEvent(Tui::ZKeyEvent* event)
{
    QString name = event->text();
    if (event->key() == Tui::Key_Delete) {
        name = "Delete";
    } else if (name == " ") {
        name = "Space";
    }
    const bool plain = event->modifiers() == 0 || event->modifiers() == Tui::ShiftModifier;
    if (const auto it = m_keys.constFind(name); plain && it != m_keys.cend()) {
        (*it)();
        return;
    }
    Tui::ZListView::keyEvent(event);
}

}  // namespace Widgets
