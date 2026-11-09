// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>

namespace skate3::assets::save_icon {

// ==== saves ==== Where TU3 puts the save icon (research/SAVE_ICON.md). RECOVERED (TU3, sk83_tu3 copy):
// * Every memcard write shows the icon through Sk8IFEMemcard::ShowMemcardActivityIcon(true, delete) 82522310 ->
//   FrontEndManager::EnableAutoSaveTag(true, delete) 825DF4F8 -> autosave.apt's _global.Save_EnableTag(central, delete), which
//   plays the root timeline's "central" section (the stage centre, 640,360) when its first argument is "true" and "corner"
//   (1148,630 less Screen_EdgeOffset: bottom right) otherwise.
// * The argument is FrontEndManager+0x1A0, read at that moment. Front-end states set it while a save of theirs is due and
//   clear it again: FrontEndState_CaC::Shutdown 82603358 sets it (Edit Skater's Finish; the user's RexGlue capture
//   2026-11-01 17-50-26 shows that save centred on black), and the CAS shutdown operation's completion (825FAAF0 case 2) /
//   CaC::OnUpdate state 3 (before PopState) clear it. The other setters (Keyboard, Options, Replay Editor, Extras' cheat
//   codes, MagazinePromo, an online state) have no port save while they are up; see the research note.
// The flag is process-wide, like the FrontEndManager singleton.
void set_central(bool central);
bool central();

// A memcard write started (ShowMemcardActivityIcon(true, ...)): the host shows the icon, placed by central() as it is now
// (TU3 reads +0x1A0 at this call, so a flag cleared later in the same frame does not move it). Profile writes (ProfileSave)
// and content writes / deletes (Save Park, My Parks delete) call it; the delete flag only reaches the movie's unused second
// argument, so deletes look the same.
void notify_write();
struct Request {
    std::uint64_t serial = 0; // notify_write() calls so far in this process
    bool central = false;     // central() at the latest call
};
Request last_request();

} // namespace skate3::assets::save_icon
