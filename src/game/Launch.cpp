// SPDX-License-Identifier: GPL-3.0-only
// STUB: replaced by the game workstream
#include "game/Launch.h"

namespace game {

core::Result<std::unique_ptr<GameSession>> launch(instances::Instance&, const LaunchOptions&, core::Job&, std::function<void(const LogLine&)>)
{
    return core::fail("Not implemented yet.");
}

}  // namespace game
