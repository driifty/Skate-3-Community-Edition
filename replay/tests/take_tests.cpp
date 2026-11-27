// ==== replay ==== take.hpp take_text / take_from_text: a take written as text comes back bit for bit (every channel, key, interval
// and selector), and what is not a take is refused. A headless render draws through the take it reads.
#include "skate3/replay/take.hpp"

#include <cstdio>

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++failures; }
}
} // namespace

int main() {
    using namespace skate3::replay;
    for (const double seconds : {5.0, 180.0}) {
        Take spaced;
        const double frame = 1.0 / (seconds * 30.0);
        check(spaced.camera.insert(frame, false, frame), "insert on the first interior replay frame");
        const double first = spaced.camera.start(1);
        check(!spaced.camera.can_insert(first, frame), "reject a duplicate key at the same boundary");
        check(!spaced.camera.can_insert(first + 0.5 * frame, frame), "reject a key inside one frame");
        check(spaced.camera.insert(first + frame, false, frame), "insert a key one frame from the previous key");
        check(spaced.camera.count() == 3 && !spaced.camera.hard_cut_after(0) && !spaced.camera.hard_cut_after(1),
              "adjacent advanced keys remain on a single camera clip");
        check(spaced.camera.insert(1.0 - frame, true, frame), "insert on the last interior replay frame");
    }
    Take t;
    t.length = 20.316;
    t.param = 0.4;
    t.start_head = 0.25;
    t.end_head = 0.75;
    check(t.camera.insert(0.5, true, 1.0 / 600.0), "insert a hard cut on the camera channel");
    t.camera.keys[2].eye = {1.5f, -2.25f, 3.125f};
    t.camera.keys[2].lens = 35.f;
    t.camera.keys[2].dutch = 0.1f;
    t.camera.intervals[1].selectors.eye_space = 1;
    t.camera.intervals[1].selectors.look_avatar = 3;
    check(t.time.insert(0.3, false, 1.0 / 600.0), "insert a key on the time channel");
    t.time.keys[1].scale = 50.f;
    t.shake.keys[0].type = 3.f;
    t.shake.keys[0].amplitude = 0.7f;
    t.tint.intervals[0].selectors.on = 1;
    t.tint.keys[0].near_x = -0.25f;

    const auto text = take_text(t);
    const auto back = take_from_text(text);
    check(back.has_value(), "the text reads back");
    if (back) {
        check(take_text(*back) == text, "written again, the same text");
        check(back->start_head == 0.25 && back->end_head == 0.75 && back->length == 20.316 && back->param == 0.4, "the take's heads, length and playhead");
        check(back->camera.count() == 2 && back->camera.hard_cut_after(0), "the camera channel's two clips and the hard cut");
        check(back->camera.keys[2].eye.y == -2.25f && back->camera.keys[2].lens == 35.f && back->camera.keys[2].dutch == 0.1f, "a camera key's elements");
        check(back->camera.intervals[1].selectors.eye_space == 1 && back->camera.intervals[1].selectors.look_avatar == 3, "an interval's selectors");
        check(back->time.keys[1].scale == 50.f && back->shake.keys[0].amplitude == 0.7f, "the speed and shake keys");
        check(back->tint.intervals[0].selectors.on == 1 && back->tint.keys[0].near_x == -0.25f, "a colour channel and its override");
    }
    check(!take_from_text("not a take"), "anything else is refused");
    check(!take_from_text(text.substr(0, text.size() / 2)), "a take cut short is refused");
    if (failures == 0) std::printf("take_tests: all passed\n");
    return failures == 0 ? 0 : 1;
}
