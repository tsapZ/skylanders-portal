#pragma once

// The settings menu's pages as a file for the launcher (Skylanders: Core of Light), so it can show
// every game's own settings, exactly as its F4 menu has them, and write them into the game's
// settings file without knowing the game. Started with --settings_schema=<file>, the game writes
// its pages there (JSON, below) and quits before it opens a window or reads the disc.
//
// {"version": 1, "config_file": "<the game's settings file>",
//  "pages": [{"en": "Graphics", "de": "Grafik", "settings": [
//    {"cvar": "resolution_scale", "en": ..., "de": ..., "help_en": ..., "help_de": ...,
//     "type": "bool" | "int" | "float" | "string", "category": "Graphics",
//     "default": "<compiled-in>", "value": "<now: the file, the command line or the game's own
//     default>", "restart": true, "buttons": false,
//     "options": [{"value": "1", "en": "1x (720p)", "de": "1x (720p)"}, ...],
//     "presets": {"<option>": [["<cvar>", "<value>"], ...]}, "current": "<option or empty>"}]}]}
//
// A string setting is written to the settings file quoted, every other one as it is. Rows without
// a setting (actions, the controls overview) are left out.

#include <filesystem>
#include <functional>
#include <string_view>
#include <vector>

#include "portal_rex/settings_menu.h"

namespace rex {
struct RuntimeConfig;
}  // namespace rex

namespace skylanders {

// Whether the game was started with --settings_schema (it then skips its disc check, which would
// stop it with a message box when the disc is missing).
bool SettingsSchemaRequested();

// With --settings_schema: loads the GPU plugin into `config` if it isn't yet (its settings, such
// as the internal resolution, exist only then), writes `pages()` with every setting's value now and
// exits the process. Call at the end of ReXApp::OnPreSetup, after the game's own defaults. Without
// the flag it does nothing.
// The graphics defaults every game uses where the owner hasn't set his own: 16x texture
// filtering (the SDK defaults to 4x; ground and floor textures seen at a shallow angle stay sharp
// for about 1 % of the frame rate), texture fetch offsets in the console's texels (the games'
// shadow and blur kernels keep their size at any resolution scale) and the water ripple
// simulation on the console's texel grid. Call from ReXApp::OnPostSetup,
// once the GPU plugin's settings exist; WriteSettingsSchemaIfRequested applies it too, so the
// launcher shows the values the game starts with.
void ApplyGraphicsDefaults();

// The SDK's native Vulkan renderer (rexgpu-native, rexglue-sdk PR #4) in place of the Xenos one: the games'
// "DirectX or Vulkan" choice gpu_backend = "native", gpu_plugin = "native" by hand, or Automatic with
// automatic_renderer = "native" (unless a card was picked for Direct3D 12). Vulkan only; it has none
// of the Xenos renderer's own settings (native surfaces) and loads no texture packs; texture patches work
// (TexturePatchesWork). False again once LoadChosenGpuPlugin had to fall back to the Xenos one (no Vulkan, a failed
// start before, rexgpu-native.dll missing).
bool NativeRenderer();

// Whether the game draws with Vulkan: gpu_backend = "vulkan", the native renderer, or no Direct3D 12 here (Linux).
// False on Windows once the native one or Vulkan was left out: the standard one then runs on Direct3D 12.
bool VulkanRenderer();

// Whether the renderer takes the SDK's texture patches (button_prompts.h, sharper_pictures.h): the standard one with
// Direct3D 12 and the native one, not the standard one with Vulkan. Ask after LoadChosenGpuPlugin.
bool TexturePatchesWork();

// Fits a game's pages to this system: without D3D12 (Linux) "DirectX or Vulkan" doesn't offer it and says that
// Automatic is Vulkan (SSARecomp #80). And to the renderer of this start: what Automatic takes, why the native one is
// left out, and which rows do nothing with it. The settings menu and the launcher's schema both call it.
void FitPagesToSystem(std::vector<SettingsPage>& pages);

// Tells the player once, on the screen and in his language, that the standard renderer runs because the native one failed or
// can't run here, or DirectX 12 because Vulkan's last start showed no picture (rex/system/gpu_start_guard.h). After FitPagesToSystem, once the menus exist: RegisterSettingsMenu
// calls it. UI thread.
void TellRendererLeftOut();

// Whether this start is the one with the plain picture (plain_picture, F4 > Game): Core of Light's and the game's own
// settings for the picture are the console's, on the renderer tested most. LoadChosenGpuPlugin sets them as if they stood on
// the command line, so they win over the settings file and are never written into it.
bool PlainPicture();

// Loads the GPU plugin for that choice into config.graphics, unless one is there: the native one on Vulkan, else
// config.gpu_plugin ("xenos" when empty) on gpu_backend. When the native one can't be loaded,
// the Xenos one on "any" instead (Direct3D 12 on Windows), with a line in the log, not the SDK's fatal message. "vulkan"
// becomes Direct3D 12 on Windows for the one start after a start that ended before a picture. Call in
// OnPreSetup, so the plugin's settings exist before the game's defaults set them.
void LoadChosenGpuPlugin(rex::RuntimeConfig& config);

// One-time updates of a settings file an older setup wrote, counted by settings_version in the file. 1 (Core of
// Light #240): every setup until December 2026 wrote render_target_path_d3d12 = "rtv" (Fast), and that
// overrode the SDK's own choice, which takes the Exact path (ROV) on Intel graphics older than Arc: Fast draws
// garbled, blown-out textures there (a UHD 620 player's pictures, both paths). Such a "rtv" becomes "auto" once;
// Fast chosen again afterwards stays. Without the setting in the file it reads "auto" too, so the menu names it.
// Does nothing while the command line sets it (a test run), when the file doesn't exist, or where the setting
// doesn't exist (the native renderer, Linux: the update waits for a start that has it). Call in OnPreSetup right
// after LoadChosenGpuPlugin (the setting belongs to the Xenos plugin), with the game's settings file.
void UpdateOldSettings(const std::filesystem::path& settings_path);

// An HD texture pack for the game: <Documents>\Skylanders\Textures\<game> (beside the figure
// pictures, Pictures\<game>), used when that folder exists and texture_replace_dir isn't set
// otherwise. A pack is the rexglue-sdk's <hash>.dds files: the textures texture_dump_dir writes,
// made bigger (e.g. 4x by an AI upscaler) in the same block format. hd_textures = false in the
// settings file turns it off; the menus have no row for it. Then the button prompts
// (button_prompts.h), when they are on. Call from OnPostSetup.
void UseTexturePack(const std::filesystem::path& user_data_root, std::string_view game);

void WriteSettingsSchemaIfRequested(rex::RuntimeConfig& config,
                                    const std::function<std::vector<SettingsPage>()>& pages,
                                    const std::filesystem::path& config_file);

}  // namespace skylanders
