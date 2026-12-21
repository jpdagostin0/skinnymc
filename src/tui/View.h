// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <memory>

#include <ftxui/component/component_base.hpp>

namespace tui {

/// A component that hands weak references to itself to workers, whose results may arrive after it was closed.
class View : public ftxui::ComponentBase, public std::enable_shared_from_this<View> {};

}  // namespace tui
