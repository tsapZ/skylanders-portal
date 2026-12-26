// Scripted controller input for automated test runs (--input_script=<file>).
//
// The keyboard emulation only reads keys while the game window has the focus, so a test that
// drives the game from outside breaks as soon as anything else takes the foreground (a system
// dialog, a notification). This plays a fixed timeline instead, independent of the focus, as an
// extra input device that merges with the controller and keyboard like the keyboard does.
//
// Script: one command per line or ';'-separated, '#' starts a comment. Each command starts when
// the previous one ends; the timeline starts when the game starts.
//   wait <seconds>
//   tap <button>             press for 120 ms
//   hold <button> <ms>
//   stick <x> <y> <ms>       left stick, x and y in -1..1
//   rstick <x> <y> <ms>      right stick, the same (the camera, and what the game turns with it);
//                            y up = +1 as XInput has it, before the game's own invert setting. Sticks
//                            reach the state reads only (no thumb keystrokes), a later line for the
//                            same stick wins while both run, and --input_record keeps the left stick only
//   pad <buttons|-> <x> <y> <ms>
//                            buttons (joined with '+', lt/rt for the triggers, '-' for none) and
//                            the left stick together for that long: what --input_record writes
//   also <command>           a tap, hold, stick, rstick or pad line that doesn't hold up the timeline: the next
//                            line starts with it (also hold lb 3000; rstick 0 1 1000)
//   log <text>               writes a log line, to find a point of the timeline in the log
//   fps <seconds>            measures the guest frame rate over that time and logs it, with the
//                            longest time between two frames and how many took over 50 ms
//                            (stutter); a scripted run also logs the process's memory every 30 s
//   scan <hex> [<hex> ...]   logs where this big-endian u32 sequence is in guest memory
//                            (hit0, hit1, ... in the order logged)
//   poke <hex addr> <hex>    writes a big-endian u32 to guest memory
//   dump <hex addr> <words>  logs that many big-endian u32 from guest memory, 8 per line
//   save <hex addr> <hex bytes> <file>
//                            writes that much guest memory to a file, unchanged (big-endian;
//                            pages that are not mapped come out as zeros): snapshots at
//                            different moments, compared offline, find state fields
//   watch <hex addr> [<hex> [<hex snapshot addr> <hex words>]]
//                            logs which guest functions write this address, only writes of that
//                            big-endian value if given, and copies guest memory at the first hit
//                            (write_watch.h)
//   watchread <hex addr>     the same for reads and writes
//   pollwatch <hex addr> [<n>]
//                            polls this big-endian u32 instead of trapping its writes and logs the
//                            call chains and guest registers of the threads in recompiled code at
//                            each of its first n changes (16): no exceptions at all (write_watch.h)
//   unwatch                  ends the watch (or poll watch) and logs the writers
//   For watch, watchread, pollwatch, poke and dump the address can also be hit<n>[+<hex>]: the
//   n-th hit of the last scan, plus an offset, or *<hex>[+<hex>]: the pointer stored at that
//   address when the command runs, plus an offset. For data whose heap address changes from run
//   to run.
//   stacks [<samples>]       logs where every thread is (call chains named by guest function),
//                            3 samples 250 ms apart by default: finds where the game hangs
//   crash                    crashes in the program's own code: what the crash log and the start guard
//                            of the native renderer make of a crash that isn't the renderer's
//   renderdoc [n]            captures the next n guest frames with an attached RenderDoc
//   player <n>               the scripted controller `as` points at (controller 1 without one) plays as
//                            player n (1-4) from now on; 0: "Not playing", as on the players page
//   as <n>                   the tap/hold/pad/stick/rstick lines after it go to scripted controller n (1-4):
//                            each one the script presses with is its own device; 2-4 play as players 2-4
//                            from the start. Live lines reach only the controllers the script itself
//                            uses; `as` holds across live batches
//   key <name>               presses a key for the app's key binds (F4, F6, F9; names as in the
//                            bind_* settings), e.g. to open an overlay
//   place <slot> <file>      puts a figure file straight onto the emulated portal's slot (0-15),
//                            past the portal menu, e.g. a second sidekick for the portal check
//   remove <slot>            takes the figure off that slot again
//   putback                  if the game wants back the Skylander just taken off and takes no
//                            other (portal_menu.h PlayerSkylanderWantedBack, Giants in a shop),
//                            puts that one back; else nothing
//   shot <name> [full]       saves the game's picture (without the menus over it, at most 960
//                            wide; with "full" every pixel, for comparing sharpness) as <name>.png
//                            next to the script file: on the game's own timeline, so it also
//                            comes at the right moment after a waitfor
//   trap <slot> <villain>    puts a new trap holding that villain (its name, e.g. Chompy Mage)
//                            onto the slot, as the portal developer tools (F8) make one
//   set <name> <value>       changes a setting while the game runs, as the F4 menu does (its change
//                            callbacks run), e.g. portal_mode for a live portal switch
//   waitfor <name> <seconds> waits until a condition the game registered (RegisterScriptCondition);
//                            waitfor level:<level> <seconds> until dev/where.h reports that level
//                            holds, at most that long; the rest of the timeline moves up by the
//                            time not needed, so what follows starts at the event, not the clock
//   quit                     ends the program at once, as a crash would: nothing is finished or saved
//   close                    closes the game's window as the player does (portal_rex/closing.cpp)
//   unplug / plug            pulls the controller of `as` out and plugs it in again, as another device of the same player
//   mouse <x> <y> [click]    the menus' mouse, 0 to 1 across the window, e.g. mouse 0.2 0.45 click
//   <name> [<args>]          a command the game registered (RegisterScriptCommand), e.g. a
//                            developer build's level loading; the timeline waits while it runs
// INPUT_SCRIPT_REAL_PADS=1 in the environment: the scripted controllers count as real ones, in connection order
// (players 1 and 2 are controllers 1 and 2, nothing is set for them), for what only real ones go through
// (portal/twin_pads.h). With `also`, two can press together: as 1; also tap a; as 2; tap a
// Buttons: a b x y start back guide up down left right lb rb ls rs lt rt, or several pressed
// together joined with + (tap back+y)

#pragma once

#include <cstdint>

#include <rex/input/input.h>
#include <functional>
#include <string>

namespace rex::memory {
class Memory;
}
namespace rex::system {
class IInputSystem;
}

namespace skylanders::dev {

// Installs the scripted input device if --input_script is set. Call once the runtime exists.
// guest_frame_count returns the number of guest frames presented so far (renderdoc command);
// run_in_ui runs a function on the UI thread (key command).
void InstallInputScript(rex::system::IInputSystem* input_system, rex::memory::Memory* memory,
                        std::function<uint64_t()> guest_frame_count,
                        std::function<void(std::function<void()>)> run_in_ui);

// Script commands and waitfor conditions from outside the library, for a game's own developer
// tools. Register before InstallInputScript (a static initializer will do): the script is checked
// against them when it is read. A command runs on the script thread at its time with the rest of
// its line; a condition is asked every 50 ms while a waitfor waits for it.
// The raw state of a real controller (portal_menu_input.cpp, every poll): with --input_record=<file> the
// first one that presses something is written to the file as pad lines, to play again as a script.
void RecordPad(uint64_t device, const rex::input::X_INPUT_GAMEPAD& pad);

void RegisterScriptCommand(const std::string& name, std::function<void(const std::string& args)> run);
void RegisterScriptCondition(const std::string& name, std::function<bool()> holds);

}  // namespace skylanders::dev
