# ==== plugins ==== Plugin mods (docs/MODDING.md "Plugin mods", research/modding/PLUGINS.md): code that ships in its own .sce (a DLL
# under mod/), never in the game. The game only carries the loader (tools/deck_viewer/plugin_host.*); each plugin here builds its DLL,
# its tests and its .sce. Nothing in the game's exe depends on them (the playtest preset builds the exe only).
#   bhop    First Person Bhop: first person, Source movement, Half-Life 2 / Portal or CS:GO bunny hopping (Bhop.sce)
add_subdirectory(bhop)
