#pragma once
#include "skate3/collision.hpp"
#include "skate3/assets/skater_model.hpp"
#include "skate3/assets/object_dropper.hpp"
#include "skate3/render/debug_draw.hpp"
#include "skate3/render/snapshot.hpp"
#include "skate3/render/vk_renderer.hpp"
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

// Embeddable diagnostic viewer for physics / gameplay testing.
//
// The HOST owns the loop and simulation time: it steps its own code, then
// publishes value-copy snapshots and debug geometry, then calls frame(). The
// viewer never advances, mutates or feeds back into simulation; its free-fly /
// follow camera is presentation only.
//
//   skate3::viewer::DebugViewer viewer({.map = "private/University.skate"});
//   while (viewer.frame()) {
//       if (!paused || viewer.key_pressed('N')) step_physics();        // host code
//       viewer.publish(make_snapshot());                               // copies
//       viewer.draw().arrow(contact, contact + normal, debug_colour::yellow);
//   }
namespace skate3::viewer {

struct DebugViewerOptions {
    // .skate (visual map + embedded original collision) or .s3collision (collision only).
    std::filesystem::path map = "private/University.s3collision";
    // HOST (skate.Park editor): render-only object maps merged into a .skate map at load (geometry and collision).
    // `rotation` (rows: the object's local axes in world space) when the layout gives one (skate.Park templates tilt pieces), else `yaw`.
    // `tint`: a template piece's stored paint tint (r, g, b), the park programs' i_tint_colour (assets::merge_skate_object).
    // Object dropper (research/OBJECT_DROPPER.md): `retail` is an object read directly from the user's parkassets.big, drawn
    // from its RX2 render mesh and solid through its own retail ClusteredMesh collision; `path` is then unused. With
    // `spawn_relative`, `position` is {right, up, forward} metres from the spawn (`anchor` when set, else the map spawn facing
    // +Z) and `yaw` is added to the anchor yaw; the object is dropped onto the collision below that point (HOST placement).
    struct MapObject {
        std::filesystem::path path; std::array<float, 3> position{}; float yaw{};
        std::optional<std::array<std::array<float, 3>, 3>> rotation;
        std::optional<std::array<float, 3>> tint;
        std::shared_ptr<const assets::DropperObject> retail;
        bool spawn_relative{};
        std::optional<std::array<float, 3>> anchor; float anchor_yaw{};
    };
    std::vector<MapObject> map_objects;
    // Object dropper palette: every object the live dropper may place. Their materials / textures join the visual map at load
    // (after the native world step) so live props can use them; dropper_material_base(name) gives each one's first material id.
    std::vector<std::shared_ptr<const assets::DropperObject>> dropper_palette;
    std::optional<std::filesystem::path> skater_model;
    // Board-only S3SKTR03 rig (v2 legacy direct bindings also readable).
    // Cannot be combined with the legacy static CAS model.
    std::optional<std::filesystem::path> articulated_board_model;
    // Optional S3SKTR04 skinned character drawn with the articulated board and
    // posed each frame by the host (set_character_joint_poses).
    std::optional<std::filesystem::path> skinned_character_model;
    // Living world actors (pedestrians, AI skaters, vehicles): one skinned bundle path per
    // instance, drawn with the character and posed each frame by the host
    // (set_extra_actor_poses). Instances of one bundle share its materials and textures; an
    // instance without a pose this frame is hidden. Needs the skinned character.
    std::vector<std::filesystem::path> extra_actor_models;
    // Optional S3MATX01 normal/roughness maps (tools/material_maps.py); when set,
    // the articulated board and skinned character use the dynamically lit path.
    std::optional<std::filesystem::path> material_maps;
    std::optional<std::filesystem::path> native_material_maps; // original equations' explicit input bank/raw maps
    std::array<std::uint32_t, 7> board_part_body_ids{};
    std::array<render::Mat4, 7> board_inverse_rest{};
    std::array<render::Mat4, 2> board_truck_frames{};
    float board_truck_rest_height{};
    // Retail board shadow (postfx_deck_AO) and dynamic CSM shadows (research/SHADOWS.md).
    // Their inputs come from the user's disc data: the folder holding db.big and
    // miscboot.big. Without it both stay off and the reason is printed.
    bool board_shadow = true;
    bool dynamic_shadows = true;
    std::optional<std::filesystem::path> game_big_dir;
    bool bloom=true,colour_grade=true,reference_world_exposure=true,shipped_cube_candidate=false;
    bool auto_world_exposure=false; // --auto-exposure: EXPERIMENTAL HOST metering driven by the retail auto_exposure tuning (default: the authored maximum)
    bool native_world=true; // original supported world PS programs
    bool reference_foliage=true; // Skate 2 coverage state, S3 raster state pending
    std::string shadow_location = "university"; // render_locations collection for the sun
    std::uint32_t skater_body_id = 2;
    std::uint32_t board_body_id = 1;
    float skater_scale = 1.f;
    bool include_surfaceless = false;
    bool validation = false, vsync = true;
    // --max-frame-rate N: frame() holds each frame to at least 1 / N s (0 = uncapped); F3 turns the cap off and on.
    float max_frame_rate = 0.f;
    // Create the window without ever showing it (scripted runs, screenshots and
    // --record frames render the same; nothing pops up or takes focus).
    bool hidden = false;
    bool print_fps = false; // diagnostic: print the half-second fps with the camera position / forward (perf checks)
    std::uintptr_t embed_parent_window{}; // Existing host HWND; render this viewer as a child covering its client area.
    int width = 1600, height = 900;
    render::RenderResolution resolution{};
    std::uint32_t msaa_samples = 1; // scene MSAA (1 = off), clamped to the device
    render::UpscaleFilter upscale = render::UpscaleFilter::bicubic; // internal image -> larger window
    render::ColourMode colour = render::ColourMode::shaded;
    render::WireMode wire = render::WireMode::off;
    render::MapView map_view = render::MapView::lit;
    bool show_collision_with_map = false;
    bool show_reference_gizmos = true;
    float exposure = 1.f;
    bool glass_response = true; // false: previous diffuse-only glass, for comparison (docs/rendering/GLASS.md)
    std::optional<std::array<float, 5>> camera; // x, y, z, yaw, pitch
    bool overview = false;
    bool low_camera = false; // start in the existing Low follow camera
    std::string title = "skate3_viewer [DIAGNOSTIC - not game UI]";
    // Window handed over by a previous viewer (DebugViewer::share_window) so a district reload keeps the same window open.
    std::shared_ptr<void> reuse_window;
    std::shared_ptr<void> reuse_renderer; // same render-thread device/swapchain across a loading handoff
    struct Presentation { std::shared_ptr<void> window,renderer; };
    // Loading presentation. While the pure-CPU load steps (map parse, collision mesh, visual data) run on a worker thread the constructing
    // thread calls loading_tick repeatedly, so the host can keep drawing a loading screen with another viewer that owns the window;
    // before_renderer runs once, just before this viewer creates its renderer (the host releases that other viewer there and returns its window).
    std::function<void()> loading_tick;
    std::function<Presentation()> before_renderer;
    // One-triangle placeholder world instead of a map file: a viewer that only owns the window and renderer (used to show the loading screen).
    bool placeholder_world = false;
    bool print_controls = true;
    // Automation (tests/CI): exit after N presented frames, capture the last one.
    std::optional<std::uint64_t> frames;
    std::optional<std::filesystem::path> screenshot;
    bool screenshot_window = false; // the screenshot is the presented window image (after the upscale), not the internal one
    bool resize_test = false;
    bool defer_character_presentation = false; // keep prior pixels until host publishes initial character pose
    // Create-A-Skater: keep the set and the board in memory so replace_character can swap the skater in place.
    bool live_character = false;
    bool pick_test = false; // deterministic 3x3 click grid through the normal inspection handler
};

class DebugViewer {
public:
    // Keep the retained picker window responsive during asset replacement,
    // without submitting a loading overlay or touching GPU resources.
    static bool pump_shared_window(const std::shared_ptr<void>&);
    explicit DebugViewer(const DebugViewerOptions&);
    ~DebugViewer();
    DebugViewer(const DebugViewer&) = delete;
    DebugViewer& operator=(const DebugViewer&) = delete;

    // Pumps input, applies viewer controls, draws the map, collision, published
    // bodies and this frame's debug geometry, presents, then clears draw().
    // Returns false once the window was closed (or the automation limit hit).
    bool frame();

    // The window this viewer renders into; pass it as DebugViewerOptions::reuse_window to the next viewer before this one is destroyed.
    std::shared_ptr<void> share_window() const;
    std::shared_ptr<void> share_renderer() const;

    // Debug geometry for the NEXT frame() call (cleared after each frame).
    render::DebugDraw& draw();

    // Value-copy body transforms. Rejected snapshots are reported once via
    // last_snapshot_error() and not drawn. The latest valid snapshot is drawn
    // every frame until replaced.
    bool publish(const render::TransformSnapshot&);
    const std::string& last_snapshot_error() const;
    void set_body_shape(std::uint32_t stable_id, render::BodyShape);
    void clear_bodies();
    void set_body_debug_visible(bool visible);
    void set_gizmos_visible(bool visible);
    // Host text entry (e.g. a cheat code typed on the keyboard): suspends the viewer's own key controls (Esc, letters, digits).
    void set_text_input(bool active);

    // Camera: follow a published body (orbit with right-drag, wheel = distance), or free-fly.
    void follow(std::optional<std::uint32_t> stable_id);
    // Optional speed hint used to blend the low camera between its slow and fast chase shots.
    void set_follow_speed(float world_units_per_second);
    // Host-owned gameplay camera (the retail camera rig runs in the host): replaces the built-in low-follow approximation.
    void set_gameplay_camera(const render::FreeFlyCamera&);
    void set_board_steering(std::array<float,2> radians); // presentation copy of host drive inputs
    // Deck wobble sample (skeleton_output/wobble.rs): rolls the drawn deck about its
    // forward axis, moves it along the rolled up axis, and feeds board.rs truck tilt.
    void set_board_wobble(float tilt,float squish);
    // Skinned character: joint names of the loaded model, and one bind-space ->
    // world matrix per joint (presentation copy; empty hides the character).
    std::vector<std::string> character_joint_names() const;
    std::vector<std::int32_t> character_joint_parents() const;
    std::vector<render::Mat4> character_joint_inverse_bind() const;
    void set_character_joint_poses(std::vector<render::Mat4>);
    // Living world actors (ViewerOptions::extra_actor_models, same order): the skin of each
    // instance and its joint poses (bind-space -> world per joint; empty hides it).
    std::size_t extra_actor_count() const;
    std::vector<std::string> extra_actor_joint_names(std::size_t instance) const;
    std::vector<std::int32_t> extra_actor_joint_parents(std::size_t instance) const;
    std::vector<render::Mat4> extra_actor_inverse_bind(std::size_t instance) const;
    void set_extra_actor_poses(std::size_t instance, std::vector<render::Mat4> poses);
    // Its look: the colourise mask colours (i_colorize_red / i_colorize_blue) and the opacity. Instances of one bundle
    // share a look; the default is the identity (red, blue, opaque).
    void set_extra_actor_look(std::size_t instance, const std::array<float, 3>& red, const std::array<float, 3>& blue, float opacity);
    // Create-A-Skater: the live i_customGraphic map per stamp zone (FrameParams::cas_graphics), held until changed.
    void set_cas_graphics(const std::array<render::FrameParams::CasGraphic, 5>&);
    // Create-A-Skater (DebugViewerOptions::live_character): the skinned character replaced in the running scene, as TU3 swaps
    // the CAS character's parts in place (no scene reload). `maps` are the character's own material maps (Retail_<slot>);
    // the set's scene lighting is applied to them here. Its joint table must start with the current one (new joints
    // appended); false (and nothing changed) otherwise.
    bool replace_character(assets::SkaterModel character, std::vector<assets::MaterialMap> maps);
    // The same character with new bind-space positions (morph weights changed): one per vertex, in the loaded order.
    bool set_character_positions(std::span<const std::array<float, 3>> positions);
    // Create-A-Skater: the dynamic shadows take the active cac_camera's rendering collection (csm_cas_*, csm_freeskate);
    // an unknown name restores rendering/cascade_shadowmap.
    void set_shadow_collection(std::string_view name);
    // HOST visual fallback (deck viewer --host-hands): the old relaxed finger curl.
    void set_character_hand_curl(float radians);
    // Presentation bounds only (e.g. placing the CAS preview on its set floor).
    std::optional<float> character_pose_min_y(const std::vector<render::Mat4>&) const;
    std::optional<float> board_pose_min_y(const render::TransformSnapshot&) const;
    std::optional<render::Mat4> board_root_bind() const;
    std::optional<std::uint32_t> followed() const;
    const render::FreeFlyCamera& camera() const;
    void set_camera(const render::FreeFlyCamera&);

    // Original collision (read-only) for host-side debug queries.
    const CollisionWorld& collision() const;
    // ==== object dropper ==== live props (research/OBJECT_DROPPER.md): replace all dynamic geometry / collision at once.
    void set_dynamic_props(std::span<const assets::SkateVertex> vertices, std::span<const std::uint32_t> indices);
    void set_dynamic_collision(std::vector<Triangle> triangles);
    std::optional<std::uint32_t> dropper_material_base(const std::string& object_name) const;
    // Grind splines of a .skate map (its rails and WMET extensions, the inputs
    // of a static grind provider); empty for .s3collision maps.
    const std::vector<assets::SkateRail>& map_rails() const;
    const std::vector<assets::SkateExtension>& map_grind_extensions() const;

    // Host input. Viewer-reserved keys: WASD QE Shift Ctrl, 1-6, Z C G X R B O M V I P L,
    // [ ] J K F1 F2 F3 F, Esc, mouse. Free for the host: Space, N, T, Y, U, H, 7-9, 0,
    // F4-F12, arrows, Enter, Tab, and letters not listed above.
    bool key_pressed(int virtual_key) const; // went down this frame
    bool key_down(int virtual_key) const;

    // Appended to the window title (e.g. "tick 1200 | paused").
    void set_status(std::string);

    // Frontend integration: decoded original RX2 textures and authored APT batches.
    void upload_ui_textures(std::span<const assets::SkateTexture>);
    void set_ui_frame(std::vector<render::UiVertex>, std::vector<render::UiBatch>);
    void set_world_ribbons(std::vector<render::RibbonVertex>, std::vector<render::RibbonBatch>); // visual-indicator ribbons (world space)
    void set_screen_blur(const render::ScreenBlur&); // FE background blur under the UI

    // Last left-click collision hit (inspection raycast, one-sidedness ignored).
    void set_preview_visible(bool);
    bool character_pose_ready() const;
    std::optional<RayHit> last_pick() const;

    // Capture the next frame's internal render image to a PNG.
    void request_screenshot(std::filesystem::path);
    // Capture the next frame's internal render image into memory; the callback runs once that frame is drawn.
    void request_capture(std::function<void(const render::Capture&)>);
    // Replace the pixels of an uploaded UI texture slot (zero-based, same dimensions).
    void update_ui_texture(std::uint32_t slot, const assets::SkateTexture&);
    void request_close();

    std::uint64_t presented_frames() const;
    std::uint64_t validation_messages() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace skate3::viewer

