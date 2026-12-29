#include "portal_rex/settings_schema.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <filesystem>
#include <string_view>
#include <utility>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/gpu_plugin.h>
#include <rex/system/gpu_start_guard.h>

#include "portal/data_folder.h"
#include "portal/renderer_choice.h"
#include "portal/texts.h"
#include "portal_rex/button_prompts.h"
#include "portal_rex/menu_draw.h"
#include "portal_rex/portal_menu.h"
#include "portal_rex/sharper_pictures.h"
#include "portal_rex/settings_file.h"

REXCVAR_DEFINE_STRING(settings_schema, "", "Launcher",
                      "Write the settings menu's pages to this file (JSON) and quit; for the "
                      "Core of Light launcher");
REXCVAR_DEFINE_INT32(settings_version, 0, "Runtime",
                     "Which one-time updates the settings file has had (the game writes it; settings_schema.h: UpdateOldSettings)");
REXCVAR_DEFINE_BOOL(hd_textures, true, "Graphics",
                    "Use the HD texture pack in Documents\\Skylanders\\Textures\\<game> when there "
                    "is one (false: the game's own textures); read at start");
REXCVAR_DEFINE_BOOL(plain_picture, false, "Launcher",
                    "For one start: the picture as plain as on the console, to find out where a wrong picture comes from "
                    "(F4 > Game). Your own picture settings stay in the settings file");

namespace skylanders {
namespace {

std::string Json(std::string_view s) {
  std::string out = "\"";
  for (const char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (static_cast<unsigned char>(c) < 0x20) {
          char escaped[8];
          std::snprintf(escaped, sizeof(escaped), "\\u%04x", static_cast<unsigned char>(c));
          out += escaped;
        } else {
          out += c;  // UTF-8 goes through as it is
        }
    }
  }
  return out + "\"";
}

const char* TypeName(rex::cvar::FlagType type) {
  switch (type) {
    case rex::cvar::FlagType::Boolean: return "bool";
    case rex::cvar::FlagType::Int32:
    case rex::cvar::FlagType::Int64:
    case rex::cvar::FlagType::Uint32:
    case rex::cvar::FlagType::Uint64: return "int";
    case rex::cvar::FlagType::Double: return "float";
    default: return "string";
  }
}

std::string Options(const std::vector<SettingOption>& options) {
  std::string out = "[";
  for (size_t i = 0; i < options.size(); ++i) {
    if (i) out += ", ";
    out += "{\"value\": " + Json(options[i].value) + ", \"en\": " + Json(options[i].en) +
           ", \"de\": " + Json(options[i].de) + "}";
  }
  return out + "]";
}

// One setting as JSON, or empty for a row without one.
std::string SettingJson(const Setting& s) {
  std::string out = "{";
  const auto texts = [&] {
    return "\"en\": " + Json(s.en) + ", \"de\": " + Json(s.de) + ", \"help_en\": " + Json(s.help_en) +
           ", \"help_de\": " + Json(s.help_de);
  };
  if (s.preset) {
    // A preset: its options and the settings each one stands for.
    out += "\"preset\": true, " + texts() + ", \"options\": " + Options(s.options) + ", \"presets\": {";
    for (size_t i = 0; i < s.options.size(); ++i) {
      if (i) out += ", ";
      out += Json(s.options[i].value) + ": [";
      const auto values = s.preset(s.options[i].value);
      for (size_t k = 0; k < values.size(); ++k) {
        const rex::cvar::FlagEntry* info = rex::cvar::GetFlagInfo(values[k].first);
        out += std::string(k ? ", " : "") + "[" + Json(values[k].first) + ", " + Json(values[k].second) +
               ", " + Json(info ? info->category : "") + ", " +
               Json(info ? TypeName(info->type) : "string") + "]";
      }
      out += "]";
    }
    out += "}, \"current\": " + Json(s.current ? s.current() : "") + ", \"restart\": " +
           (s.restart ? "true" : "false") + "}";
    return out;
  }
  if (s.cvar.empty()) return {};
  const rex::cvar::FlagEntry* info = rex::cvar::GetFlagInfo(s.cvar);
  if (!info) return {};  // a setting of a part this build doesn't have
  // Copied out: the pointer is only valid until the registry changes.
  const std::string category = info->category, default_value = s.key_bind ? KeyDefault(s.cvar) : info->default_value;
  const char* type = TypeName(info->type);
  const bool restart = s.restart || info->lifecycle != rex::cvar::Lifecycle::kHotReload;
  out += "\"cvar\": " + Json(s.cvar) + ", " + texts() + ", \"type\": " + Json(type) +
         ", \"category\": " + Json(category) + ", \"default\": " + Json(default_value) +
         ", \"value\": " + Json(rex::cvar::GetFlagByName(s.cvar)) + ", \"restart\": " +
         (restart ? "true" : "false") + ", \"buttons\": " + (s.buttons ? "true" : "false") +
         ", \"enabled_by\": " + Json(s.enabled_by) + ", \"shown_by\": " + Json(s.shown_by) + ", \"options\": " + Options(s.options) + "}";
  return out;
}

}  // namespace

bool SettingsSchemaRequested() { return !REXCVAR_GET(settings_schema).empty(); }

// What Automatic takes. "standard" goes back to Direct3D 12 (the standard Vulkan renderer on Linux) without a new
// build: one line in the settings file. A game changes the default for everyone with SetFlagAsProgramDefault, or the
// word here does for all six.
REXCVAR_DEFINE_STRING(automatic_renderer, "standard", "GPU",
                      "What gpu_backend = any (Automatic) takes: standard (Direct3D 12, on Linux the standard Vulkan "
                      "renderer) or native (the native Vulkan renderer, where it works)")
    .allowed({"standard", "native"})
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

namespace {
// Set by LoadChosenGpuPlugin when the native renderer was chosen but couldn't be loaded (the Xenos one runs in its
// place, on Direct3D 12 where there is one): from then on the games set the Xenos defaults as usual.
std::atomic<bool> g_native_fell_back{false};
// The same for gpu_backend = "vulkan" on Windows: this start runs on Direct3D 12 (the SDK's gpu_start_guard).
std::atomic<bool> g_vulkan_left_out{false};

// Asks portal/renderer_choice.h with the settings as they are now.
template <typename Question>
auto Ask(Question question) {
  const std::string backend = rex::cvar::GetFlagByName("gpu_backend");
  const std::string plugin = rex::cvar::GetFlagByName("gpu_plugin");
  portal::RendererChoice choice{backend, plugin, g_native_fell_back.load(std::memory_order_relaxed)};
#if !defined(_WIN32)
  choice.has_d3d12 = false;  // whatever the settings file says
#endif
  choice.automatic_native = REXCVAR_GET(automatic_renderer) == "native";
  const std::string card = rex::cvar::GetFlagByName("d3d12_adapter");
  choice.card_chosen = !card.empty() && card != "-1";
  choice.vulkan_left_out = g_vulkan_left_out.load(std::memory_order_relaxed);
  return question(choice);
}

// How the settings menu names the renderers, by language (0 English or its translation, 1 German): from the page itself, so
// a new name there is right here too.
struct RendererNames {
  std::string native[2] = {"New Vulkan", "Neues Vulkan"};
#if defined(_WIN32)
  std::string standard[2] = {"DirectX 12", "DirectX 12"};
  std::string vulkan[2] = {"Vulkan", "Vulkan"};  // the standard renderer's other one
#else
  std::string standard[2] = {"Vulkan", "Vulkan"};
#endif
  std::string where[2] = {"F4", "F4"};
};
RendererNames g_names;

// Why the standard renderer runs, as LeftOutNote tells it; empty when it was chosen or nothing is to tell.
std::string LeftOutText(int language) {
  const auto fallback = rex::system::GetGpuFallback();
  if (!fallback) return {};
  using rex::system::GpuFailure;
  const portal::LeftOut why = fallback->failure == GpuFailure::kNoVulkan   ? portal::LeftOut::kNoVulkan
                              : fallback->failure == GpuFailure::kNoDevice ? portal::LeftOut::kUnable
                                                                           : portal::LeftOut::kFailed;
  const std::string* left_out = g_names.native;
#if defined(_WIN32)
  if (fallback->renderer == rex::system::GuardedRenderer::kVulkan) left_out = g_names.vulkan;
#endif
  return portal::LeftOutNote(why, fallback->by_hand, language == 1, left_out[language], g_names.standard[language],
                             g_names.where[language]);
}

void ReplaceAutomaticName(Setting& s, const std::string (&name)[2]) {
  for (SettingOption& o : s.options) {
    if (o.value != "any") continue;
    o.en = std::string(texts::T("Automatic")) + " (" + name[0] + ")";
    o.de = "Automatisch (" + name[1] + ")";
  }
}
}  // namespace

bool NativeRenderer() { return Ask(portal::RunsNative); }

bool VulkanRenderer() { return Ask(portal::RunsVulkan); }

bool TexturePatchesWork() { return Ask(portal::PatchesTextures); }

// "DirectX or Vulkan": the names for the notes, and what Automatic takes in this start.
static void FitRendererRow(const SettingsPage& page, Setting& s) {
  for (const SettingOption& o : s.options) {
#if defined(_WIN32)
    constexpr std::string_view kStandard = "d3d12";
#else
    constexpr std::string_view kStandard = "vulkan";
#endif
    std::string* names = o.value == "native" ? g_names.native : o.value == kStandard ? g_names.standard : nullptr;
#if defined(_WIN32)
    if (o.value == "vulkan") names = g_names.vulkan;
#endif
    if (!names) continue;
    names[0] = portal::PlainName(texts::T(o.en, o.de));
    names[1] = portal::PlainName(o.de);
  }
  if (rex::cvar::GetFlagByName("started_by_launcher") == "true") {
    // This menu has no Graphics page then: the launcher changes it.
    g_names.where[0] = g_names.where[1] = "Core of Light";
  } else {
    g_names.where[0] = "F4 > " + texts::T(page.en, page.de) + " > " + texts::T(s.en, s.de);
    g_names.where[1] = "F4 > " + page.de + " > " + s.de;
  }
  if (Ask(portal::AutomaticTakesNative)) ReplaceAutomaticName(s, NativeRenderer() ? g_names.native : g_names.standard);
  for (int language = 0; language < 2; ++language) {
    const std::string note = LeftOutText(language);
    if (note.empty()) continue;
    // Translated before the line is added: a text with one line that has no entry stays English as a whole.
    if (!language) s.help_en = texts::T(s.help_en, s.help_de);
    (language ? s.help_de : s.help_en) += "\n\n" + note + ".";
  }
}

// Rows that do nothing with the renderer of this start say so, and one whose setting its plugin doesn't even have goes.
static void FitRowsToRenderer(SettingsPage& page) {
  // The render path belongs to the standard renderer's Direct3D 12 part.
  std::erase_if(page.settings, [](const Setting& s) {
    return s.cvar == "render_target_path_d3d12" && !rex::cvar::GetFlagInfo(s.cvar);
  });
  if (!VulkanRenderer()) return;
  for (Setting& s : page.settings) {
    // hd_textures: texture packs load in the Direct3D 12 cache only (texture_replace_dir). The other settings of these
    // pages were looked up in the native renderer one by one, 2026-12-26: they work there.
    if (s.cvar != "d3d12_adapter" && s.cvar != "hd_textures") continue;
    s.help_en = texts::T(s.help_en, s.help_de);  // before a line is added, see FitRendererRow
#if defined(_WIN32)
    const auto nothing = [](int language) {
      return texts::Fill(texts::Pick(language == 1, "Does nothing with the renderer that runs now (%s or Vulkan): only %s has it.",
                                     "Bewirkt beim gerade laufenden Renderer (%s oder Vulkan) nichts: das kann nur %s."),
                         {g_names.native[language], g_names.standard[language]});
    };
    s.help_en = nothing(0) + "\n" + s.help_en;
    s.help_de = nothing(1) + "\n" + s.help_de;
    if (s.cvar == "d3d12_adapter" && Ask(portal::AutomaticTakesNative)) {
      s.help_en += "\n" + texts::Fill(texts::T("With a card chosen here, Automatic uses %s."), {g_names.standard[0]});
      s.help_de += "\nMit einer hier gew\xC3\xA4hlten Karte nutzt Automatisch " + g_names.standard[1] + ".";
    }
#else
    s.help_en = std::string(texts::T("Does nothing here: only the Windows version has it.")) + "\n" + s.help_en;
    s.help_de = "Bewirkt hier nichts: das kann nur die Windows-Version.\n" + s.help_de;
#endif
  }
}

void FitPagesToSystem(std::vector<SettingsPage>& pages) {
#if !defined(_WIN32)
  for (SettingsPage& page : pages) {
    for (Setting& s : page.settings) {
      if (s.cvar != "gpu_backend") continue;
      std::erase_if(s.options, [](const SettingOption& o) { return o.value == "d3d12"; });
      for (SettingOption& o : s.options) {
        if (o.value != "any") continue;
        o.en = "Automatic (Vulkan)";
        o.de = "Automatisch (Vulkan)";
      }
      s.help_en =
          "Two ways for the game to use your graphics card. If all is well, leave it on Automatic.\n"
          "Vulkan: tested the most.\n"
          "New Vulkan (experimental, was called Native Vulkan): faster on weak graphics cards and "
          "handhelds. Some effects may look wrong.";
      s.help_de =
          "Zwei Wege, wie das Spiel deine Grafikkarte nutzt. L\xC3\xA4uft alles gut, lass es auf Automatisch.\n"
          "Vulkan: am meisten getestet.\n"
          "Neues Vulkan (experimentell, hie\xC3\x9F Natives Vulkan): schneller auf schwachen Grafikkarten "
          "und Handhelds. Manche Effekte k\xC3\xB6nnen falsch aussehen.";
    }
  }
#endif
  // The lines added below are put together here, so in the menus' language of this start. The launcher's look at the settings
  // stays English and German, it has a language of its own.
  if (!SettingsSchemaRequested()) menu_draw::GermanText();
  for (SettingsPage& page : pages) {
    for (Setting& s : page.settings) {
      if (s.cvar == "gpu_backend") FitRendererRow(page, s);
    }
  }
  for (SettingsPage& page : pages) FitRowsToRenderer(page);
}

void TellRendererLeftOut() {
  menu_draw::GermanText();  // sets the language of LeftOutText(0)
  const std::string en = LeftOutText(0), de = LeftOutText(1);
  if (en.empty() || !rex::system::TakeGpuFallbackNote()) return;
  REXLOG_INFO("Renderer: told the player that the standard one runs ({})", rex::system::GetGpuFallback()->reason);
  // Long enough to be still there when the black start is over.
  PostPortalToast(en.c_str(), de.c_str(), 20.0f);
}

bool PlainPicture() { return REXCVAR_GET(plain_picture); }

namespace {
// What the plain picture leaves out: everything a wrong picture came from before that a setting switches (native surfaces and
// the larger 3D scene in Core of Light #120 and others), and what is only there to look better.
constexpr std::pair<const char*, const char*> kPlain[] = {
    {"resolution_scale", "1"},        {"scene_size", ""},
    {"gpu_native_surfaces", "false"}, {"gpu_lazy_resolve_copies", "false"},
    {"gpu_native_resolves", "false"},  // the third one only DirectX 12 has (TrapTeamRecomp #40)
    {"present_effect", "bilinear"},   {"present_dither", "false"},
    {"swap_post_effect", "none"},     {"anisotropic_override", "-1"},
    {"sharper_pictures", "false"},    {"hd_textures", "false"},
    {"ultrawide_fov", "false"},       {"ultrawide_hud", "false"},
};

void UsePlainPicture() {
  std::string without;
  for (const auto& [name, value] : kPlain) {
    if (!rex::cvar::GetFlagInfo(name)) continue;  // another renderer's, or another game's
    if (rex::cvar::SetFlagFromCommandLine(name, value) && rex::cvar::GetFlagByName(name) == value) continue;
    without += (without.empty() ? "" : ", ") + std::string(name);
  }
  REXLOG_INFO("Plain picture: on for this start, nothing of it is saved{}{}", without.empty() ? "" : "; not set: ", without);
}
}  // namespace

void LoadChosenGpuPlugin(rex::RuntimeConfig& config) {
  struct AfterLoading {  // the plugin's own settings exist from then on
    ~AfterLoading() {
      if (PlainPicture()) UsePlainPicture();
    }
  } after_loading;
  if (PlainPicture()) {
#if defined(_WIN32)
    rex::cvar::SetFlagFromCommandLine("gpu_backend", "d3d12");
#else
    rex::cvar::SetFlagFromCommandLine("gpu_backend", "vulkan");
#endif
    rex::cvar::SetFlagFromCommandLine("gpu_plugin", "xenos");
    config.gpu_plugin = "xenos";
  }
#if !defined(_WIN32)
  // A settings file from Windows, or from before the choice went away on Linux: the plugin would refuse it with an
  // error in the log and the SDK take Vulkan after all. "any" is what it means here, also in the menu.
  if (rex::cvar::GetFlagByName("gpu_backend") == "d3d12") {
    REXLOG_INFO("Renderer: D3D12 is chosen, but there is none on this system: Vulkan");
    rex::cvar::SetFlagByName("gpu_backend", "any");
  }
#endif
  // The launcher's look at the settings makes no graphics device and remembers nothing.
  if (SettingsSchemaRequested()) {
    rex::system::SetGpuDeviceCheck({});
    rex::system::SetGpuDirect3D12Check({});
  }
  // The program has to end when a guarded renderer fails this late, so no note in the game can say it.
  rex::system::SetGpuStartFailedText([] {
    const int language = menu_draw::GermanText() ? 1 : 0;
#if defined(_WIN32)
    const std::string& failed = (NativeRenderer() ? g_names.native : g_names.vulkan)[language];
#else
    const std::string& failed = g_names.native[language];
#endif
    const std::string& standard = g_names.standard[language];
    return texts::Fill(texts::Pick(language == 1, "%s could not start. Start the game again: it uses %s then.",
                                   "%s konnte nicht starten. Starte das Spiel noch einmal: Es nimmt dann %s."),
                       {failed, standard});
  });
  if (NativeRenderer()) config.gpu_plugin = "native";
  if (config.gpu_plugin.empty()) config.gpu_plugin = "xenos";
  if (config.graphics) return;
  if (config.gpu_plugin == "native") {
    // rexgpu-native creates its device only for "any" and "vulkan"; with the settings file's "d3d12" it
    // failed to load and the SDK stopped with a message box (2026-12-04).
    config.graphics = rex::system::LoadGpuPlugin("native", "vulkan");
    if (config.graphics) {
      REXLOG_INFO("Renderer: native Vulkan (experimental){}",
                  Ask(portal::NativeChosen) ? "" : ", taken by Automatic (automatic_renderer = native)");
      return;
    }
    // No Vulkan on this PC, a failed start before (the SDK's gpu_start_guard) or its DLL missing: "any", so that
    // Windows gets Direct3D 12 and not the Vulkan that just didn't work. The player's gpu_backend stays as it is;
    // NativeRenderer, VulkanRenderer and TexturePatchesWork answer for the renderer that runs.
    REXLOG_WARN("Renderer: the native Vulkan renderer could not be loaded, using the standard one");
    g_native_fell_back.store(true, std::memory_order_relaxed);
    config.gpu_plugin = "xenos";
    config.graphics = rex::system::LoadGpuPlugin("xenos", "any");
    return;
  }
  config.graphics = rex::system::LoadGpuPlugin(config.gpu_plugin, rex::cvar::GetFlagByName("gpu_backend"));
  // "vulkan" whose last start ended before a picture: the SDK took Direct3D 12 for this one, the setting stays.
  const auto fallback = rex::system::GetGpuFallback();
  if (fallback && fallback->renderer == rex::system::GuardedRenderer::kVulkan) {
    REXLOG_WARN("Renderer: Vulkan did not start last time, using Direct3D 12 this time");
    g_vulkan_left_out.store(true, std::memory_order_relaxed);
  }
}

void UpdateOldSettings(const std::filesystem::path& settings_path) {
  constexpr const char* kPath = "render_target_path_d3d12";
  // Only the D3D12 part of the Xenos plugin has it. Not on Linux, not with the native renderer: there the update
  // waits for a start that has it, else a "rtv" would stay for a later switch back to the Xenos renderer.
  if (!rex::cvar::GetFlagInfo(kPath)) return;
  const rex::cvar::Source source = rex::cvar::GetFlagSource(kPath);
  // Unset, the SDK chooses by itself (render_target_cache.cpp: any value but rtv and rov); "auto" says so in
  // the menu. A program default, so it isn't written into the file by that.
  if (source == rex::cvar::Source::kDefault && rex::cvar::GetFlagByName(kPath).empty()) {
    rex::cvar::SetFlagAsProgramDefault(kPath, "auto");
  }
  if (settings_path.empty() || REXCVAR_GET(settings_version) >= kSettingsVersion) return;
  std::error_code ec;
  if (!std::filesystem::is_regular_file(settings_path, ec)) return;
  if (source != rex::cvar::Source::kDefault && source != rex::cvar::Source::kConfig) return;
  if (source == rex::cvar::Source::kConfig && rex::cvar::GetFlagByName(kPath) == "rtv") {
    rex::cvar::SetFlagByName(kPath, "auto");
    WriteSetting(settings_path, "GPU/D3D12", kPath, "\"auto\"");
    REXLOG_INFO("Settings: the render path is Automatic now (was Fast from an older setup)");
  }
  WriteSetting(settings_path, "Runtime", "settings_version", std::to_string(kSettingsVersion));
}

void ApplyGraphicsDefaults() {
  // F4 > Game > Show FPS (and F3) shows the SDK's debug overlay: as the games' FPS display, just the frame
  // rate, without the "Debug" window and the SDK's build stamp at the bottom (Core of Light issue 175: the build line
  // distracts; rexglue-sdk fix/overlay-fps-only). Only when nothing set them, so the full overlay stays one setting
  // away for testing.
  for (const auto& [cvar, value] : {std::pair<const char*, const char*>{"debug_overlay_compact", "true"},
                                    std::pair<const char*, const char*>{"debug_overlay_build_stamp", "false"}}) {
    if (rex::cvar::GetFlagSource(cvar) == rex::cvar::Source::kDefault &&
        !rex::cvar::SetFlagAsProgramDefault(cvar, value)) {
      REXLOG_WARN("Could not set {} to {}", cvar, value);
    }
  }
  // Only when nothing set it: 4x is the SDK's own default, so a chosen 4x (anisotropic_override = 3
  // in the settings file) counted as unset and became 16x again (a colleague's report and fix,
  // Core of Light #21).
  if (rex::cvar::GetFlagSource("anisotropic_override") == rex::cvar::Source::kDefault &&
      !rex::cvar::SetFlagAsProgramDefault("anisotropic_override", "5")) {
    REXLOG_WARN("Could not set anisotropic_override to 16x");
  }
  // Texture fetch offsets in the console's texels at every resolution scale (the SDK, like Xenia,
  // divides them by the scale by default). The games blur their shadows, bloom and blur effects
  // with fixed kernels (the later games a 9-tap one, -4..4 texels); divided, a kernel shrinks with
  // the scale, and at scale 2 the shadows had stair-stepped edges where the console's are soft
  // (ImaginatorsRecomp #12; the same blur in Trap Team, SuperChargers and Swap Force). Compared
  // at scale 2 in each game, on and off. Scale 1 is the same either way. Only when nothing set it.
  // All three renderers have both settings since 2026-12-23 (the Vulkan ones got them later).
  if (rex::cvar::GetFlagSource("draw_resolution_scaled_texture_offsets") == rex::cvar::Source::kDefault &&
      !rex::cvar::SetFlagAsProgramDefault("draw_resolution_scaled_texture_offsets", "false")) {
    REXLOG_WARN("Could not set draw_resolution_scaled_texture_offsets to false");
  }
  // The water ripple simulation (the discs' shaders/WaterRipple.igz: its Ripple, Blur and Normals
  // pixel shaders, Swap Force's, SuperChargers' and Imaginators' own builds) steps each texel from
  // its neighbours one console texel away, the coordinates made in the vertex shader. At scale 2
  // that split it into one simulation per host texel and the ripples where a Skylander wades came
  // out grainy (SwapForceRecomp #76); on the console's texel grid they ripple as on the console.
  // The hashes are the SDK's of each shader's microcode (Swap Force's seen in a shader dump, the
  // other two computed from their discs' files). Only when nothing set it.
  if (rex::cvar::GetFlagSource("draw_resolution_guest_grid_shaders") == rex::cvar::Source::kDefault &&
      !rex::cvar::SetFlagAsProgramDefault("draw_resolution_guest_grid_shaders",
                                "8866B05163554699,2DF71E8FBF9ACA5C,E92701C0A83CB5DC,"    // SF
                                "BC6A70F217359FB0,DED34DC51E632121,9CCDC876248D6FC0,"    // SC
                                "12288C4056FDEAD8,3561F4FF40DF3C8A,0B730E004D3A390F")) {  // IM
    REXLOG_WARN("Could not set draw_resolution_guest_grid_shaders");
  }
  // Not graphics, but every game's shared default lives here: Sound output Stereo. The SDK's
  // "auto" plays 5.1 whenever Windows has the output set up for surround, and with headphones or two
  // speakers on such an output the voices the games put on the center channel alone were lost (80 %
  // of Trap Team's French talk, Core of Light #154; Spyro's Adventure's movies, #61). Stereo mixes
  // the center into both sides; real surround speakers play everything either way, and Automatic
  // gives them the surround back (owner 2026-11-25). Only when nothing set it, so a chosen
  // Automatic stays.
  if (rex::cvar::GetFlagSource("audio_channels") == rex::cvar::Source::kDefault &&
      !rex::cvar::SetFlagAsProgramDefault("audio_channels", "stereo")) {
    REXLOG_WARN("Could not set audio_channels to stereo");
  }
}

// True when a texture pack is in use.
static bool UseHdPack(const std::filesystem::path& user_data_root, std::string_view game) {
  if (rex::cvar::HasNonDefaultValue("texture_replace_dir")) return true;
  // Where SharedPicturesDir (portal_menu.h) puts the pictures, with Textures for Pictures.
  const std::filesystem::path dir =
      SharedBase(user_data_root) / "Textures" / std::filesystem::path(std::u8string(game.begin(), game.end()));
  std::error_code ec;
  if (!std::filesystem::is_directory(dir, ec)) return false;
  const std::u8string u8 = dir.u8string();
  if (!REXCVAR_GET(hd_textures)) {
    REXLOG_INFO("HD textures off (hd_textures = false): the game's own, not {}", std::string(u8.begin(), u8.end()));
    return false;
  }
  if (!rex::cvar::SetFlagAsProgramDefault("texture_replace_dir", std::string(u8.begin(), u8.end()))) return false;
  REXLOG_INFO("HD textures from {}", std::string(u8.begin(), u8.end()));
  return true;
}

void UseTexturePack(const std::filesystem::path& user_data_root, std::string_view game) {
  // A texture patch wins over a pack's file of the same texture: with a pack in use the pictures stay the pack's.
  if (!UseHdPack(user_data_root, game)) UseSharperPictures(game);
  // The button prompts (button_prompts.h): texture patches, which win over a pack's file of the same texture.
  UseButtonPrompts(game);
}

void WriteSettingsSchemaIfRequested(rex::RuntimeConfig& config,
                                    const std::function<std::vector<SettingsPage>()>& pages,
                                    const std::filesystem::path& config_file) {
  const std::string target = REXCVAR_GET(settings_schema);
  if (target.empty()) return;
  if (!config.graphics && !config.gpu_plugin.empty()) {
    config.graphics = rex::system::LoadGpuPlugin(config.gpu_plugin);
  }
  ApplyGraphicsDefaults();  // as the game sets them once it runs
  const std::u8string file = config_file.u8string();
  // plain_picture: this game knows the start with the plain picture, so the launcher offers it.
  std::string out = "{\"version\": 1, \"config_file\": " + Json(std::string(file.begin(), file.end())) +
                    ", \"plain_picture\": true, \"pages\": [";
  bool first_page = true;
  std::vector<SettingsPage> all = pages();
  FitPagesToSystem(all);
  for (const SettingsPage& page : all) {
    std::string settings;
    for (const Setting& s : page.settings) {
      const std::string json = SettingJson(s);
      if (json.empty()) continue;
      settings += (settings.empty() ? "" : ", ") + json;
    }
    if (settings.empty()) continue;
    out += std::string(first_page ? "" : ", ") + "{\"en\": " + Json(page.en) + ", \"de\": " + Json(page.de) +
           ", \"settings\": [" + settings + "]}";
    first_page = false;
  }
  out += "]}\n";
  const std::u8string u8(target.begin(), target.end());
  std::ofstream f(std::filesystem::path(u8), std::ios::binary | std::ios::trunc);
  f << out;
  f.close();
  REXLOG_INFO("Settings schema written to {} ({} bytes)", target, out.size());
  rex::FlushLogging();
  // Before any window or the runtime: nothing to shut down. Without static destructors, as the
  // input script's quit does (the loaded GPU plugin's would run after the host's).
  std::_Exit(f ? 0 : 1);
}

}  // namespace skylanders
