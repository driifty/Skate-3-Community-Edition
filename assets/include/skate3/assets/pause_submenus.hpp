// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// The pause crossbar's offline submenus, each the retail movie run by RetailScreen with the native side TU3's FE state
// gives it (research/PAUSE_SUBMENUS.md has the evidence: FE states, natives, return shapes).
#include "skate3/assets/retail_screen.hpp"
#include <array>

namespace skate3::assets {

class ProfileSave;

// The profile's game settings block (TU3 ProfileBackEnd, dword_8306707C + 0x80; defaults sub_824FFAB0; saved as chunk
// "ProfileBackEnd::Settings" v13). Game Settings, the Music Player and On Screen Help edit it; the host applies it.
struct GameSettings {
    float sfx_volume = 1.f, dialog_volume = 1.f, music_volume = 1.f; // +0x80 / +0x84 / +0x88
    bool subtitles = false;      // +0x9D (on by default only for IT / ES / NL / other UI languages)
    bool minimap = true;         // +0x9E
    bool trick_analyzer = false; // +0x9F On Screen Help
    bool manual_meter = false;   // +0xA1 On Screen Help
    bool vibration = true;       // +0xA3
    bool hud = true;             // +0xA4
    bool cameraman = false;      // +0xA5
    int units = 1;               // +0xA8 0 metric, 1 imperial
    int difficulty = 1;          // +0xB4 Play Mode: 0 Easy, 1 Normal (the factory default), 2 Hardcore
    int hom_mode = 0;            // +0xB8 Hall of Meat mode
    int camera_angle = 0;        // +0xBC 0 low, 1 high
    bool invert_y = false, invert_x = false; // +0xC0 / +0xC1 offboard axes
    bool auto_sign_in = true;    // +0xC2
    bool grind_transparency = false;         // +0xC3
    std::array<bool, 5> skatefeed{true, true, true, true, true}; // +0xC4..+0xC8 boot flow, chyron, incoming, outgoing, status
    int music_mode = 1;          // settings+212: 1 Interactive, 2 Playlist (Music Player)
    bool operator==(const GameSettings&) const = default;
};

// Learn > Trick Guide: tricks/trickguide.swf, FrontEndState_TrickGuide (FE state 14). Three levels (categories,
// sub-categories, tricks) from scoring_trickcategory / scoring_tricksubcategory / scoring_trick (private/menu/trickguide.txt).
class TrickGuideScreen final : public RetailScreen {
public:
    explicit TrickGuideScreen(std::shared_ptr<const AptMovieContext>);
    struct Item { std::string title, desc; bool has_tricks = false; std::array<int, 12> slots{}; std::vector<Item> children; };
    const std::vector<Item>& categories() const { return categories_; }
protected:
    void on_prepare() override { if (categories_.empty()) load(); }
    void on_open() override;
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    const std::vector<Item>* rows() const;           // the current level's entries
    const Item* highlighted() const;
    bool has_sub_menu() const;                        // CurrItemHasSubMenu 0x826192A0
    void select(int index);                           // OnMenuSelect 0x82618D98
    void load();                                      // data_dir is set by the host after construction
    std::vector<Item> categories_;
    int level_ = 0, selection_ = 0;
    std::array<int, 2> history_{};
    bool skipped_level1_ = false;                     // a category with one sub-category lists its tricks directly
    std::array<int, 12> slots_{};                     // SetNewTrickName 0x82619D38
};

// Options > Extras: main/extras.swf, FrontEndState_Extras (18). Cheat codes are typed on the PC keyboard (TU3 pushes the
// system keyboard, state 46); Credits pushes CreditsScreen (state 25); videos lists the fe_movie entries.
class CreditsScreen;
class ExtrasScreen final : public RetailScreen {
public:
    explicit ExtrasScreen(std::shared_ptr<const AptMovieContext>);
    void set_credits(CreditsScreen* credits) { credits_ = credits; }
    bool input(FeInput) override;
    void update(double seconds) override;
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const override;
    bool is_open() const override;
    // Cheat code entry (option 0): the host feeds typed characters while entering() is true.
    bool entering() const { return entering_ && RetailScreen::is_open(); }
    bool code_empty() const { return code_.empty(); }
    void type(char c);
    void erase();
    void submit();
    std::string last_result; // the TU3 popup text of the last code (English), for the host to show
protected:
    void on_open() override { entering_ = videos_ = false; code_.clear(); }
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    void show_code();
    CreditsScreen* credits_ = nullptr;
    bool videos_ = false, entering_ = false;
    std::string code_;
};

// Extras > Credits: extras/credits.swf (FE state 25) rolling the retail data/credits/credits.txt (FECredits natives).
class CreditsScreen final : public RetailScreen {
public:
    explicit CreditsScreen(std::shared_ptr<const AptMovieContext>);
protected:
    void on_prepare() override { load(); }
    void on_open() override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    struct Line { std::string text; int size = 18; float spacing = 2.f; };
    void load();
    std::vector<Line> lines_;
};

// SinglePlayer > Profile: Career: profile/offline_skateProfile.swf (FE state 61): progression, stats, personal bests.
// There is no career save in the port yet: counts and values read zero (the rows, titles and milestones are the game's).
class ProfileScreen final : public RetailScreen {
public:
    explicit ProfileScreen(std::shared_ptr<const AptMovieContext>);
    std::int64_t board_sales = 0;
protected:
    void on_prepare() override { if (!loaded_) load(); }
    void on_open() override;
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    void load();
    bool loaded_ = false;
    struct Row { std::string title, icon; int total = 0; std::array<bool, 3> icons{}; }; // icons: skater / park / challenge
    std::vector<std::string> stats_, bests_;
    Row career_, challenges_;
    std::vector<Row> milestones_, groups_; // progression_summary_group leaves (private/menu/progression.txt)
    int tab_ = 0;
};

// Options > Music Player: musicplayer/musicplayertest.swf (FE state 26): volume, Interactive / Playlist mode, the song
// list with on/off and the playing song. No audio plays yet: it edits the settings the music system reads.
class MusicPlayerScreen final : public RetailScreen {
public:
    MusicPlayerScreen(std::shared_ptr<const AptMovieContext>, GameSettings&);
    int current = 0;       // the playing song (index)
    std::vector<std::uint32_t> songs;
    std::vector<bool> enabled;
protected:
    void on_prepare() override { if (!loaded_) load(); }
    void on_open() override;
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    void load();
    GameSettings& settings_; // music_volume (settings+136 = +0x88) and music_mode
    bool loaded_ = false;
    int tab_ = 0, highlighted_ = 0;
    bool edit_ = false;
};

// Options > Game Settings: options/options.swf (FE state 45, template 90). Screens and rows are the TU3 tables
// (CrossbarTables::settings_rows / settings_screens); values live in GameSettings.
class VideoCalibrationScreen;
class OptionsScreen final : public RetailScreen {
public:
    OptionsScreen(std::shared_ptr<const AptMovieContext>, const CrossbarTables&, GameSettings&);
    void set_video_calibration(VideoCalibrationScreen* screen) { calibration_ = screen; }
    bool free_play = false;      // Video Settings picks screen 6 (free skate) instead of 4 (career)
    bool input(FeInput) override;
    void update(double seconds) override;
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const override;
    bool is_open() const override;
    std::function<void(int row)> changed; // a value row changed (row index): the host applies live settings (HUD)
protected:
    void on_open() override;
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    int row_at(int index) const;  // screens[+68][index] (-1 outside the list)
    void change(int row, int direction);
    const CrossbarTables& tables_;
    GameSettings& settings_;
    VideoCalibrationScreen* calibration_ = nullptr;
    int screen_ = 0, selection_ = -1; // Options +68 / +72
};

// Game Settings > Video Calibration: options/videocal.swf (FE state 51, template 91): three static pages stepped by A / B.
class VideoCalibrationScreen final : public RetailScreen {
public:
    explicit VideoCalibrationScreen(std::shared_ptr<const AptMovieContext>);
protected:
    void on_open() override;
    bool on_input(FeInput) override;
private:
    int step_ = 0; // +60
};

// Create > Replay Editor: replay2/replay_editor2 (FE state 12 Replay2; replay_editor3 is not in the game data). The host records
// the presentation and shows frame `cursor`; this screen is the timeline / effects / camera UI (FEReplayMenu natives 825AD800).
struct ReplayModel {
    int frames = 0;               // recorded frames (the editor's 30 fps time base)
    double cursor = 0.0;          // playhead frame
    int start = 0, end = 0;       // start / end heads (frames)
    bool playing = false;
    int mode = 6;                 // ReplayEditorMode: 1 Play, 6 EditTimeline, 7 EditOrbitCam, 8 EditTripodCam, 9 EditGameCam, 11 EditSimpleEffects
    int camera = 3;               // eReplayCameraType of the take: 0 Follow, 1 Tripod, 2 Free, 3 Game
    int edit_row = 0;             // GetEditIndex: the effects row (kEdit* 0 Follow, 1 Tripod, 2 Game, 7 Speed)
    int speed = 100, shake = 0;   // GetSimpleSpeedSetting (HOST percent steps) / GetShakeCamType 0..3
    float scrub = 0.f;            // host analog scrub (-1 rewind .. 1 forward: L / R trigger)
};
class ReplayEditorScreen final : public RetailScreen {
public:
    ReplayEditorScreen(std::shared_ptr<const AptMovieContext>, ReplayModel&);
    void update(double seconds) override;
protected:
    void on_open() override;
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    void move_playhead();
    ReplayModel& model_;
    double last_cursor_ = -1.0;
};

// SinglePlayer > Edit Skaters: TeamSkater_Selection/team_management (TeamManagement natives 825C3498). The roster, team name
// and logos are career-save data; without a save the team is the player alone with the empty team name.
// TeamManagement is FE state 63 (vtable 0x82305898, OnEnter 0x82651900 opens screen 108, ReceiveInput 0x82651EE0, OnMenuSelect
// 0x82651C70). X / Change Name push the keyboard state 46 (team name / the selected teammate's name); Y shows the logo grid
// (SetState 20); Import Skater pushes state 68. HOST: the PC keyboard types the name in place (Enter accepts, Esc / B cancels);
// the team name, logo and player name are kept in `save_path` (the port has no career save).
class ImportSkaterScreen;
class TeamManagementScreen final : public RetailScreen {
public:
    explicit TeamManagementScreen(std::shared_ptr<const AptMovieContext>);
    std::function<void()> edit_skater;   // "Edit Skater": the host pushes Create-A-Skater
    // "Import Skater" pushes state 68 over this one; B there pops back here.
    void set_import(ImportSkaterScreen* screen) { import_ = screen; }
    bool is_open() const override;
    bool input(FeInput) override;
    void update(double seconds) override;
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const override;
    std::string player_name = "The Legend"; // the profile name (ProfileData +40); the skater picker's player row text (the movie adds '#')
    std::filesystem::path save_path = "private/cas/team.txt";
    // ==== saves ==== The profile save: when set, the team name / logo come from its Progression::TeamData and the player name
    // from its ProfileData (save_hooks::read_team), and every change is written back there too (save_path stays a mirror).
    ProfileSave* profile = nullptr;
    // The player card's portrait: TU3 renders each teammate's profile photo (FrontEndState_TeamManagement_Profile_%d.Texture,
    // 0x82640EB0); HOST: an image the host captures (empty: no portrait).
    std::string portrait_image;
    // Name entry (the keyboard state 46): the host feeds typed characters while entering().
    bool entering() const { return entry_ != Entry::none && RetailScreen::is_open(); }
    void type(char c);
    void erase();
    void submit();
    void cancel();
    static constexpr std::size_t kMaxName = 16; // the 17-byte name buffers (0x827C7418)
protected:
    void on_prepare() override;
    void on_open() override;
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    enum class Entry { none, team, teammate };
    struct Logo { std::string name, asset; };
    void save() const;
    void refresh_entry();
    std::vector<Logo> logos_;   // private/menu/teamlogos.txt
    std::string team_name_, logo_asset_, typed_;
    Entry entry_ = Entry::none;
    int selected_ = 0;          // dword_83083A04
    int mode_ = 0;              // +68: 0 teammates, 1 logos
    ImportSkaterScreen* import_ = nullptr;
};

// Edit Skaters > Import Skater: TeamSkater_Selection/import_skater (FE state 68, vtable 0x82305678, OnEnter 0x82653460 opens screen
// 114, ReceiveInput 0x82654270). ImportSkaters.GetSkaters (825C3E20) lists the skaters other profiles have saved, grouped under
// each source's name; the port has no other saves, so the list is empty. B pops.
class ImportSkaterScreen final : public RetailScreen {
public:
    explicit ImportSkaterScreen(std::shared_ptr<const AptMovieContext>);
protected:
    void on_open() override;
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
};

// Create > skate.Park > New Park: skatepark/parksetup (FE state 58, vtable 0x82301BD0, SkatePark natives 825B3CE0). Lots and
// templates are `world` collections (private/menu/parks.txt); A starts the chosen template's park world.
class ParkSetupScreen final : public RetailScreen {
public:
    explicit ParkSetupScreen(std::shared_ptr<const AptMovieContext>);
    struct Template { std::string name, title, thumbnail, park_file; };
    struct Lot { std::string name, title, world_stream; std::vector<Template> templates; };
    // A on an unlocked park: the host travels there (TU3 0x825D26C8 posts the world travel for the template).
    std::function<void(const Lot&, const Template&)> start_park;
protected:
    void on_prepare() override;
    void on_open() override;
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    std::vector<Lot> lots_;
    int bar_ = 0, lot_ = 0, template_ = 0; // +92 selected bar, +84 lot, +88 template
};

// SinglePlayer > Party Play: partyplay/partyplay (DLC movie; FE state 31, vtable 0x82303710, FEPartyPlay natives 825BA9A8). Four
// pages: player count (2..4), each player's skater (the marquee pros), the event (Spot Battle / S.K.A.T.E. / Hall of Meat / 1-Up)
// and its location (ChallengeAIManager's challenges of that type). Data: private/menu/partyplay.txt.
class PartyPlayScreen final : public RetailScreen {
public:
    explicit PartyPlayScreen(std::shared_ptr<const AptMovieContext>);
    struct Location { std::string challenge, title, world, start; }; // start: "x,y,z" of its start locator
    // A on a location: TU3 0x8260F838 sets GM_PartyPlay and starts that challenge in its world (the rounds are challenges).
    std::function<void(const Location&, int players)> start;
protected:
    void on_prepare() override;
    void on_open() override;
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    const std::vector<Location>& locations() const { return locations_[static_cast<std::size_t>(event_)]; }
    std::vector<std::string> skaters_;          // name ids, the marquee list 0x830C1220 (usable entries)
    std::array<std::vector<Location>, 4> locations_;
    int page_ = 0, players_ = 2, player_ = 0;  // +96 page, +100 player count, +120 player being edited
    std::array<int, 4> skater_{};               // +64.. each player's marquee index
    int event_ = 0, location_ = 0;              // PartyPlayBackEnd +12 event, +20 location
    bool started_ = false;                      // +124: input ignored once the challenge is starting
};

// The local browsers on browser/browser (CommonBrowser, screen 1; FE state 59, vtable 0x82304260; natives 825B75C0), one row of
// 8 thumbnails: Create > skate.Park > My Parks (content type 2, mode LocalSkateParkDataReady) and skate.Reel > My Replays (type
// 1, LocalVideoDataReady) / My Photos (type 0, LocalPhotoDataReady). HOST items: the parks you have placed objects in or saved
// (private/parks/<park>.layout / .name, the port's park save), A loads one; no replays or photos (the Replay Editor's saving and
// photos are not ported), so those two lists are empty.
class CommonBrowserScreen final : public RetailScreen {
public:
    explicit CommonBrowserScreen(std::shared_ptr<const AptMovieContext>);
    enum class Content { photos = 0, videos = 1, parks = 2 }; // GetCurrentContentType
    void set_content(Content content) { content_ = content; } // before open()
    struct Park { std::string lot, title, world_stream, date, name; }; // name: the saved name (Save Park), else empty
    std::function<void(const Park&)> load_park; // OnMediaThumbSelected 0x825B8268
    std::filesystem::path parks_dir = "private/parks";
    AptValue global(std::string_view) override; // _global.FECommonBrowserMode_* (table 0x8302792C, value = index)
protected:
    void on_prepare() override;
    void on_open() override;
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    int data_ready_mode() const; // LocalPhotoDataReady 2 / LocalVideoDataReady 3 / LocalSkateParkDataReady 4
    Content content_ = Content::parks;
    std::vector<Park> parks_;
    int index_ = 0, window_ = 0; // +80 selected item, +96 window of 8
};

// A typed name over popup/sk8popup (the Popup natives: GetDescription, GetNumOptions, GetOption, IsPopupCancelable): the port's
// stand-in for TU3's keyboard state 46, which shows the console's keyboard. The description is the title and the text typed so
// far; A accepts, B cancels. Used by Save Park (0x8270A278: ID_SKATEPARK_NAME_PARK, alphanumeric, the park's current name).
class TextEntryPopup final : public RetailScreen {
public:
    explicit TextEntryPopup(std::shared_ptr<const AptMovieContext>);
    std::string title_id;                          // the localized prompt
    std::function<std::string()> initial_text;     // asked on every open
    std::function<void(const std::string&)> accepted;
    std::size_t max_length = 16;
    bool entering() const { return RetailScreen::is_open(); }
    void type(char c);
    void erase();
protected:
    void on_open() override;
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    std::string text_;
};

// Edit Skaters > Edit Skater (Create-A-Skater, FE state 15): assets/create_skater.hpp.

// skate.Park editor (LB + B "Edit Park" in a park): objectdropper/objectdropper (FE state 53, SkatePark natives 825B3CE0).
// The catalogue is the game's (private/menu/park_catalog.txt: fe_park_categories + the parkassets recipes); the host places
// the chosen object (HOST: in front of the skater, previewed as its bounds until the park reloads with it).
struct ParkEditModel {
    struct Item { std::string name, asset; };
    struct Sub { std::string name, label, icon; std::vector<Item> items; };
    struct Super { std::string name, label, icon; std::vector<Sub> subs; };
    std::vector<Super> supers;
    int super_index = 0, sub_index = 0, item_index = 0;
    bool selecting_sub = true;
    enum class Mode { free_cam, catalog, manipulate } mode = Mode::free_cam;
    float yaw = 0.f, distance = 4.f;   // the held object's turn and distance ahead (manipulate)
    // The live cursor (world x y z) the host moves with the left stick, and the editor camera's heading it follows; unset when the
    // editor opens (the host starts it `distance` ahead of the skater). `distance_seen` turns up / down into a nudge.
    std::optional<std::array<float, 3>> cursor;
    float camera_yaw = 0.f, distance_seen = 4.f;
    std::string held;                  // asset being placed ("" = none)
    int placed = 0, deleted = 0;       // what the host did this session (the park reloads when either is non-zero)
    bool place_request = false, delete_request = false;
    // Object dropper outside a park (the open world): the movie's world-spawner mode (SkatePark.IsWorldSpawner true,
    // AreWeInSkatePark false), props only. Placed objects are live session props (host), not a park layout.
    bool world_spawner = false;
    // Move an existing prop: the host sets pick_available while the cursor is on one; A then asks it to pick that prop up
    // (pick_request) and the screen goes straight to manipulate, where A places it again.
    bool pick_available = false, pick_request = false;
    const Item* current_item() const;
};
class ObjectDropperScreen final : public RetailScreen {
public:
    ObjectDropperScreen(std::shared_ptr<const AptMovieContext>, ParkEditModel&);
    AptValue global(std::string_view) override; // _global.FEObjectDropperScreenMode_* (registered natively)
protected:
    void on_prepare() override;
    void on_open() override;
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    ParkEditModel& model_;
};

// Learn > On Screen Help overlays (HUDManager2 components; Game Settings +0x9F / +0xA1 gate them, IsEnabled 0x8266A2F8 /
// 0x82669938). The movies never call IntroComplete; the host keeps them open and calls set_enabled every frame.
// hud2/manualmeter.swf (screen 43): the producer 0x8255E080 and Tick 0x8266A310.
class ManualMeterHud final : public RetailScreen {
public:
    explicit ManualMeterHud(std::shared_ptr<const AptMovieContext>);
    void set_enabled(bool on);   // OnShow 0x8266A220 SetScreenState(43, 7) / OnHide 0x8266A278 SetScreenState(43, 6)
    // One game tick: `balance` = -right stick Y (-1..1, positive = tail side), whether the skater is in a manual and on the ground.
    void feed(float balance, bool in_manual, bool on_ground, double dt);
    bool enabled() const { return enabled_; }
private:
    bool enabled_ = false;
    int state_ = 0, sent_ = -1;  // ManualMeterHUDData +16; the last SetScreenState
    double timer_ = 0.0;
};
// hud2/trickanalyser.swf (screen 42): after a trick, the gesture of its first input (gFETrickGuideGestures) animates in.
class TrickAnalyzerHud final : public RetailScreen {
public:
    explicit TrickAnalyzerHud(std::shared_ptr<const AptMovieContext>);
    void set_enabled(bool on);   // OnShow 0x82669878 SetScreenState(42, 1) / OnHide 0x826698D8 SetScreenState(42, 2)
    void show_trick(std::string gesture, bool regular); // TrickAnalyzerHUDData::SetTrick 0x8266B560, then SetScreenState(42, 3)
    static std::string gesture_name(int input); // gFETrickGuideGestures (TU3 0x830273C8): 58 / 59 -> ""
    bool enabled() const { return enabled_; }
protected:
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    bool enabled_ = false, regular_ = true, pending_ = false; // pending: data arrived while hidden (Tick sends 3 once shown)
    std::string gesture_;
};

} // namespace skate3::assets
