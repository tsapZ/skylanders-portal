#include "portal/texts.h"
#include "portal/texts_files.h"

#include <algorithm>
#include <atomic>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace skylanders::texts {

namespace {

constexpr char kBetween = '\x1f';  // between an English text and the German one that tells its meaning

struct Table {
  std::string language;
  std::unordered_map<std::string, std::string> entries;  // trimmed English, or English + kBetween + German
  // Texts that are no entry by themselves (several lines, spaces around), once put together, and those without a translation.
  std::mutex mutex;
  std::unordered_map<std::string, std::string> made;
};

// A table is never freed: T() hands out pointers into it, and there are only as many as the languages a player tries.
std::atomic<Table*> g_table{nullptr};
std::mutex g_set_mutex;
std::multimap<std::string, std::string, std::less<>>& Added() {
  static std::multimap<std::string, std::string, std::less<>> added;
  return added;
}

bool Space(char c) { return c == ' ' || c == '\n' || c == '\t' || c == '\r'; }

std::string_view Trim(std::string_view text) {
  while (!text.empty() && Space(text.front())) text.remove_prefix(1);
  while (!text.empty() && Space(text.back())) text.remove_suffix(1);
  return text;
}

bool HasLetter(std::string_view text) {
  return std::any_of(text.begin(), text.end(), [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || static_cast<unsigned char>(c) >= 0x80;
  });
}

const std::string* Find(const Table& table, std::string_view english, std::string_view german) {
  if (!german.empty()) {
    std::string key(english);
    key += kBetween;
    key += german;
    if (const auto it = table.entries.find(key); it != table.entries.end()) return &it->second;
  }
  const auto it = table.entries.find(std::string(english));
  return it == table.entries.end() ? nullptr : &it->second;
}

// `english` put together from its lines and the spaces around them; the English text itself when a line has no entry (half a
// text in each language reads worse than an English one).
std::string Make(const Table& table, std::string_view english, std::string_view german) {
  const std::string_view core = Trim(english);
  if (core.empty()) return std::string(english);
  const size_t lead = size_t(core.data() - english.data());
  std::string out(english.substr(0, lead));
  if (const std::string* whole = Find(table, core, Trim(german))) {
    out += *whole;
  } else if (core.find('\n') == std::string_view::npos) {
    // "Vibration, player 2": the words, and the number after them as it is.
    const size_t words = Trim(core.substr(0, core.find_last_not_of("0123456789") + 1)).size();
    if (const std::string* found = words && words < core.size() ? Find(table, core.substr(0, words), {}) : nullptr) {
      out += *found;
      out += core.substr(words);
    } else {
      // "3: not connected": the number before the words.
      const size_t digits = std::min(core.find_first_not_of("0123456789"), core.size());
      const std::string* after = digits && core.substr(digits).starts_with(": ") ? Find(table, Trim(core.substr(digits + 2)), {}) : nullptr;
      if (!after) return std::string(english);
      out += core.substr(0, digits + 2);
      out += *after;
    }
  } else {
    for (std::string_view left = core; !left.empty();) {
      const size_t end = std::min(left.find('\n'), left.size());
      const std::string_view line = left.substr(0, end), words = Trim(line);
      if (HasLetter(words)) {
        const std::string* found = Find(table, words, {});
        if (!found) return std::string(english);
        out += line.substr(0, size_t(words.data() - line.data()));
        out += *found;
      } else {
        out += line;
      }
      if (end < left.size()) out += '\n';
      left.remove_prefix(std::min(end + 1, left.size()));
    }
  }
  out += english.substr(lead + core.size());
  return out;
}

const std::string* Lookup(const char* english, const char* german) {
  Table* table = g_table.load(std::memory_order_acquire);
  if (!table || !english || !*english) return nullptr;
  if (const std::string* found = Find(*table, english, german ? std::string_view(german) : std::string_view())) return found;
  std::string key(english);
  if (german) key += kBetween + std::string(german);
  const std::lock_guard lock(table->mutex);
  const auto [it, fresh] = table->made.try_emplace(std::move(key));
  // Texts put together with a name or a number in them come in many forms: the store stops growing at some point, and one more
  // is English then.
  if (fresh && table->made.size() > 20000) {
    table->made.erase(it);
    return nullptr;
  }
  if (fresh) it->second = Make(*table, english, german ? std::string_view(german) : std::string_view());
  return &it->second;
}

// The length of the UTF-8 character at the start of `text`, 0 for none (overlong forms and surrogates too).
size_t Utf8Length(std::string_view text) {
  const auto at = [&](size_t i) { return i < text.size() ? static_cast<unsigned char>(text[i]) : 0u; };
  const unsigned c = at(0);
  const auto more = [&](size_t from, size_t to) {
    for (size_t i = from; i < to; ++i) {
      if ((at(i) & 0xC0) != 0x80) return false;
    }
    return true;
  };
  if (c < 0x80) return text.empty() ? 0 : 1;
  if (c >= 0xC2 && c <= 0xDF) return more(1, 2) ? 2 : 0;
  if (c >= 0xE0 && c <= 0xEF) {
    if ((c == 0xE0 && at(1) < 0xA0) || (c == 0xED && at(1) > 0x9F)) return 0;
    return more(1, 3) ? 3 : 0;
  }
  if (c >= 0xF0 && c <= 0xF4) {
    if ((c == 0xF0 && at(1) < 0x90) || (c == 0xF4 && at(1) > 0x8F)) return 0;
    return more(1, 4) ? 4 : 0;
  }
  return 0;
}

// The text of a line: "\n" a new line, "\\" a backslash. False for control characters and broken UTF-8.
bool Unescape(std::string_view line, std::string& out) {
  out.clear();
  for (size_t i = 0; i < line.size();) {
    if (line[i] == '\\' && i + 1 < line.size()) {
      out += line[i + 1] == 'n' ? '\n' : line[i + 1];
      if (static_cast<unsigned char>(line[i + 1]) < 0x20 || static_cast<unsigned char>(line[i + 1]) >= 0x7F) return false;
      i += 2;
      continue;
    }
    const size_t length = Utf8Length(line.substr(i));
    if (length == 0 || (length == 1 && (static_cast<unsigned char>(line[i]) < 0x20 || line[i] == 0x7F))) return false;
    out.append(line.substr(i, length));
    i += length;
  }
  return true;
}

void Take(Table& table, std::string_view file) {
  for (Entry& entry : ReadEntries(file)) {
    std::string key = std::move(entry.english);
    if (!entry.german.empty()) key += kBetween + entry.german;
    table.entries.insert_or_assign(std::move(key), std::move(entry.text));
  }
}

struct Known {
  const char* name;
  const char* own;
};
// Every language of the games' `language` settings and the ones players asked for; a file may exist for any of them.
constexpr Known kKnown[] = {
    {"english", "English"},
    {"german", "Deutsch"},
    {"french", "Fran\xC3\xA7" "ais"},
    {"italian", "Italiano"},
    {"dutch", "Nederlands"},
    {"spanish", "Espa\xC3\xB1ol"},
    {"spanish_latam", "Espa\xC3\xB1ol (Latinoam\xC3\xA9rica)"},
    {"portuguese", "Portugu\xC3\xAAs (Brasil)"},
    {"polish", "Polski"},
    {"swedish", "Svenska"},
    {"norwegian", "Norsk"},
    {"danish", "Dansk"},
    {"finnish", "Suomi"},
};

bool IsKnown(std::string_view language) {
  return std::any_of(std::begin(kKnown), std::end(kKnown), [&](const Known& k) { return language == k.name; });
}

}  // namespace

const char* T(const char* english) {
  const std::string* found = Lookup(english, nullptr);
  return found ? found->c_str() : english;
}
const char* T(const char* english, const char* german_text) {
  const std::string* found = Lookup(english, german_text);
  return found ? found->c_str() : english;
}
std::string T(const std::string& english) { return T(english.c_str()); }
std::string T(const std::string& english, const std::string& german_text) { return T(english.c_str(), german_text.c_str()); }

const char* Colon() { return Language() == "french" ? "\xC2\xA0: " : ": "; }

std::string PlainSpaces(std::string text) {
  static constexpr std::pair<const char*, char> kPlain[] = {
      {"\xC2\xA0", ' '},
      {"\xC4\x85", 'a'}, {"\xC4\x84", 'A'},
      {"\xC4\x87", 'c'}, {"\xC4\x86", 'C'},
      {"\xC4\x99", 'e'}, {"\xC4\x98", 'E'},
      {"\xC5\x82", 'l'}, {"\xC5\x81", 'L'},
      {"\xC5\x84", 'n'}, {"\xC5\x83", 'N'},
      {"\xC5\x9B", 's'}, {"\xC5\x9A", 'S'},
      {"\xC5\xBA", 'z'}, {"\xC5\xB9", 'Z'},
      {"\xC5\xBC", 'z'}, {"\xC5\xBB", 'Z'},
  };
  for (const auto& [letter, plain] : kPlain) {
    for (size_t at = 0; (at = text.find(letter, at)) != std::string::npos; ++at) text.replace(at, 2, 1, plain);
  }
  return text;
}

std::string Fill(std::string_view text, std::initializer_list<std::string> values) {
  std::string out;
  auto value = values.begin();
  while (!text.empty()) {
    const size_t at = std::min(text.find("%s"), text.find("{}"));
    out += text.substr(0, at);
    if (at == std::string_view::npos) break;
    if (value != values.end()) out += *value++;
    text.remove_prefix(at + 2);
  }
  return out;
}

std::vector<std::string> Languages() {
  std::vector<std::string> out;
  for (const Known& known : kKnown) {
    const std::string_view name = known.name;
    bool have = name == "english" || name == "german" || Added().contains(name);
    for (const BuiltInFile* file = kBuiltInFiles; !have && file->language; ++file) have = name == file->language;
    if (have) out.emplace_back(name);
  }
  return out;
}

std::string OwnName(std::string_view language) {
  for (const Known& known : kKnown) {
    if (language == known.name) return known.own;
  }
  return std::string(language);
}

void SetLanguage(std::string_view language, const std::filesystem::path& beside) {
  const std::lock_guard lock(g_set_mutex);
  Table* const now = g_table.load(std::memory_order_acquire);
  if (language == (now ? std::string_view(now->language) : std::string_view())) return;
  // Only known names: the name becomes part of a file's path.
  if (language == "english" || language == "german" || !IsKnown(language)) {
    g_table.store(nullptr, std::memory_order_release);
    return;
  }
  static std::map<std::string, std::unique_ptr<Table>, std::less<>> tables;
  auto it = tables.find(language);
  if (it == tables.end()) {
    auto table = std::make_unique<Table>();
    table->language = language;
    for (const BuiltInFile* file = kBuiltInFiles; file->language; ++file) {
      if (language == file->language) Take(*table, {reinterpret_cast<const char*>(file->bytes), file->size});
    }
    const auto [first, last] = Added().equal_range(language);
    for (auto added = first; added != last; ++added) Take(*table, added->second);
    if (!beside.empty()) {
      const std::string name = std::string(language) + ".txt";
      for (const std::filesystem::path& path : {beside / "lang" / name, beside / name}) {
        std::ifstream in(path, std::ios::binary);
        if (!in) continue;
        std::string text(kMaxFile + 1, '\0');
        in.read(text.data(), std::streamsize(text.size()));
        text.resize(size_t(in.gcount()));
        Take(*table, text);  // one that is too large has no entries
      }
    }
    it = tables.emplace(std::string(language), std::move(table)).first;
  }
  g_table.store(it->second.get(), std::memory_order_release);
}

std::string Language() {
  const Table* table = g_table.load(std::memory_order_acquire);
  return table ? table->language : std::string();
}

void AddBuiltIn(std::string_view language, std::string_view file) {
  const std::lock_guard lock(g_set_mutex);
  Added().emplace(std::string(language), std::string(file));
}

std::string LanguageOfConsole(uint32_t language, uint32_t country) {
  switch (language) {
    case 3: return "german";
    case 4: return "french";
    case 5: return "spanish";
    case 6: return "italian";
    case 9: return "portuguese";
    case 13: return "swedish";
    case 15: return "norwegian";
    case 16: return "dutch";
    case 1: break;
    default: return "english";
  }
  // English with a country: how the games ask for the languages the Xbox 360 had no number for.
  switch (country) {
    case 74: return "dutch";
    case 90: return "swedish";
    case 75: return "norwegian";
    case 25: return "danish";
    case 32: return "finnish";
    default: return "english";
  }
}

std::string LanguageOfMenus(std::string_view setting, std::string_view console, std::string_view system) {
  const std::vector<std::string> ours = Languages();
  const auto have = [&](std::string_view name) { return std::find(ours.begin(), ours.end(), name) != ours.end(); };
  if (setting.empty() || setting == "auto") {
    // English on the PC says little: many have it on a PC whose game speaks another language, so that one stays.
    return std::string(system != "english" && have(system) ? system : console);
  }
  // Chosen by hand, but the disc lacks it and the game speaks English instead.
  return std::string(console == "english" && have(setting) ? setting : console);
}

std::vector<std::string> Places(std::string_view text) {
  std::vector<std::string> out;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '{') {
      const size_t end = text.find('}', i);
      if (end == std::string_view::npos) break;
      out.emplace_back(text.substr(i, end + 1 - i));
      i = end;
    } else if (text[i] == '%') {
      size_t end = i + 1;
      while (end < text.size() && std::string_view("-+ #0123456789.*hljztL").find(text[end]) != std::string_view::npos) ++end;
      const char kind = end < text.size() ? text[end] : '\0';
      if (kind == '%' && end == i + 1) {
        i = end;
        continue;
      }
      if ((kind >= 'a' && kind <= 'z') || (kind >= 'A' && kind <= 'Z')) {
        out.emplace_back(text.substr(i, end + 1 - i));
        i = end;
      }
    }
  }
  return out;
}

bool SamePlaces(std::string_view english, std::string_view text) {
  // "12 % of the picture": printf would read a "% o" there. An English text with one is no format string, so its translation
  // may have a "% d" ("12 % de l'image"); where the English has none, neither may the translation.
  const auto split = [](std::string_view from, size_t& loose) {
    std::vector<std::string> places = Places(from);
    loose = std::erase_if(places, [](const std::string& place) { return place.starts_with("% "); });
    return places;
  };
  size_t in_english = 0, in_text = 0;
  const std::vector<std::string> one = split(english, in_english), other = split(text, in_text);
  return one == other && (in_text == 0 || in_english > 0);
}

std::vector<Entry> ReadEntries(std::string_view file, std::vector<std::string>* refused) {
  std::vector<Entry> out;
  if (file.size() > kMaxFile) {
    if (refused) refused->push_back("the file is larger than 2 MB");
    return out;
  }
  if (file.starts_with("\xEF\xBB\xBF")) file.remove_prefix(3);
  Entry entry;
  bool english = false;
  size_t number = 0;
  while (!file.empty()) {
    const size_t end = std::min(file.find('\n'), file.size());
    const std::string_view line = Trim(file.substr(0, end));
    file.remove_prefix(std::min(end + 1, file.size()));
    ++number;
    if (line.empty() || line[0] == '#' || line[0] == '[') continue;
    const auto refuse = [&](const char* why) {
      if (refused) refused->push_back("line " + std::to_string(number) + ": " + why);
    };
    if (line.size() < 3 || line[2] != ':') {
      refuse("not a line of an entry");
      continue;
    }
    const std::string_view code = line.substr(0, 2);
    std::string text;
    if (!Unescape(Trim(line.substr(3)), text)) {
      refuse("a character that can't be shown");
      if (code == "en") english = false;
      continue;
    }
    if (code == "en") {
      entry = {std::move(text), {}, {}};
      english = !entry.english.empty();
    } else if (!english) {
      refuse("a translation without its English line");
    } else if (code == "de") {
      entry.german = std::move(text);
    } else {
      english = false;
      if (text.empty()) continue;  // not translated yet
      if (text.size() > entry.english.size() * 8 + 200) {
        refuse("too long");
      } else if (!SamePlaces(entry.english, text)) {
        refuse("not the same places for values as in the English text");
      } else {
        entry.text = std::move(text);
        out.push_back(std::move(entry));
      }
    }
  }
  return out;
}

}  // namespace skylanders::texts
