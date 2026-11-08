#pragma once
// ==== controllers ==== the in-game controller settings page: skate3::input::pad::SettingsPage (RPCS3's pad settings dialog,
// research/RPCS3_INPUT_CONFIG.md section 6) shown through the retail options movie as Game Settings > Control Settings >
// Controller Settings (assets::HostOptionsPage, pause_submenus.hpp). LB / RB player, left / right value, A open / bind / run,
// Y bind an alternative, X clear, B back. The page's texts are host literals (no retail strings exist for them).
#include "skate3/assets/pause_submenus.hpp"
#include "skate3/input/pad_settings.hpp"

#include <string>
#include <vector>

namespace controller_settings {

class Page final : public skate3::assets::HostOptionsPage {
public:
    using Widget = skate3::input::pad::SettingsPage::Widget;
    using PageResult = skate3::input::pad::SettingsPage::Result;
    explicit Page(skate3::input::pad::Manager& pads) : pads_(pads), page_(pads) {}

    std::string entry_label() const override { return "Controller Settings"; }
    std::string entry_value() const override { return pads_.automatic() ? std::string("Automatic") : pads_.profile().profile; }
    void open() override {
        page_.open();
        labels_ = labels();
    }
    std::string title() const override { return page_.title(); }
    int count() const override { return static_cast<int>(page_.rows().size()); }
    std::string label(int r) const override { const auto* x = row(r); return x ? x->label : std::string(); }
    std::string value(int r) const override { const auto* x = row(r); return x ? x->value : std::string(); }
    std::string widget(int r) const override { const auto* x = row(r); return x && x->widget == Widget::value ? "selector" : "option"; }
    std::string description(int r) const override {
        if (!page_.status().empty()) return page_.status();
        const auto* x = row(r);
        return x ? x->description : std::string();
    }
    bool enabled(int r) const override { const auto* x = row(r); return x && x->enabled; }
    void highlight(int r) override {
        if (r != page_.selection()) page_.clear_status();
        page_.highlight(r);
    }
    Result select(int r) override { return convert(page_.select(r)); }
    Result input(skate3::assets::FeInput in, int r) override {
        using skate3::assets::FeInput;
        switch (in) {
        case FeInput::back: return convert(page_.back());
        case FeInput::left: return convert(page_.change(r, -1));
        case FeInput::right: return convert(page_.change(r, 1));
        case FeInput::option: return convert(page_.clear(r));
        case FeInput::legend: return convert(page_.alternative(r));
        case FeInput::tab_next: return convert(page_.switch_player(1));
        case FeInput::tab_previous: return convert(page_.switch_player(-1));
        default: return Result::stay;
        }
    }
    Result update(double seconds) override { return convert(page_.update(seconds)); }
    bool captures_input() const override { return page_.capturing(); }

private:
    const skate3::input::pad::SettingsPage::Row* row(int r) const {
        return r >= 0 && r < count() ? &page_.rows()[static_cast<std::size_t>(r)] : nullptr;
    }
    std::vector<std::string> labels() const {
        std::vector<std::string> out{page_.title()};
        for (const auto& x : page_.rows()) out.push_back(x.label);
        return out;
    }
    // A rebuild re-enters the movie's list state (the highlight goes back to the top); when the rows did not change, only
    // the values are refreshed so the highlight stays.
    Result convert(PageResult r) {
        switch (r) {
        case PageResult::stay: return Result::stay;
        case PageResult::close: return Result::close;
        case PageResult::refresh: case PageResult::rebuild: {
            auto now = labels();
            const bool same = now == labels_;
            labels_ = std::move(now);
            return same ? Result::refresh : Result::rebuild;
        }
        }
        return Result::stay;
    }
    skate3::input::pad::Manager& pads_;
    skate3::input::pad::SettingsPage page_;
    std::vector<std::string> labels_;
};

} // namespace controller_settings
