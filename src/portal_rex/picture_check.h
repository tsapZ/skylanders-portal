#pragma once

// Is a wrong picture only old data on the graphics card? Such a fault is gone by the time somebody else looks ("fine here", 15 of
// 26 open picture reports). So every problem note finds out by itself, on a thread and within one or two seconds: a second picture
// without doing anything (how much moves anyway), then the SDK compares what the card holds with the game's memory and loads all of
// it again (rex/graphics/util/refresh_test.h), then two more pictures. Text, and the picture after it beside the note.

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace skylanders {

class PictureCheck {
 public:
  // `note`: the note's path without an extension; `first`: its picture, as CaptureGamePicture gives it, may be empty. The picture
  // after the loading is always kept with `keep_picture`, else only when something was found. UI thread.
  static std::shared_ptr<PictureCheck> Start(const std::filesystem::path& note, int width, int height,
                                             const std::vector<uint8_t>& first, bool keep_picture);

  virtual ~PictureCheck() = default;
  // Its lines go to the end of the note's text, now or when the check is over. UI thread.
  virtual void AddLinesTo(const std::filesystem::path& note_text) = 0;
  // Whether everything is done, the lines and the picture. Any thread.
  virtual bool Over() const = 0;
  // The picture after the loading, once it is over; empty when none is kept. Any thread.
  virtual std::filesystem::path Picture() const = 0;
  // The note isn't made after all. UI thread.
  virtual void Drop() = 0;
};

// Whether a check still has something to write.
bool PictureCheckUnderWay();
// The game closes: a check under way ends at its next step. Any thread.
void StopPictureCheck();
// The same, and waits for it. UI thread.
void ShutdownPictureCheck();

// Has everything the graphics card took from the game's memory loaded again; the settings menu's "Reload the picture". Only where
// CanReloadPicture says so.
bool CanReloadPicture();
void ReloadPicture();

}  // namespace skylanders
