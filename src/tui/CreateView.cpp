// SPDX-License-Identifier: GPL-3.0-only
#include "instances/InstanceList.h"
#include "tui/App.h"
#include "tui/JobView.h"
#include "tui/VersionPicker.h"
#include "tui/Views.h"

namespace tui {

ftxui::Component createView(std::function<void()> created)
{
    auto picker = ftxui::Make<VersionPicker>("New instance", true, VersionPicker::Choice{}, [created](const VersionPicker::Choice& choice) {
        App::get().replace(jobView("Creating " + choice.name, [choice](core::Job& job) -> core::Status {
            instances::NewInstance spec{ choice.name, choice.minecraftVersion, choice.loaderUid, {}, {} };
            auto instance = instances::InstanceList::get().create(spec, job);
            if (!instance) {
                return core::fail(instance.error());
            }
            job.info("Created " + (*instance)->name() + ".");
            return {};
        }, [created](const core::Status&) { created(); }));
    });
    picker->load();
    return picker;
}

}  // namespace tui
