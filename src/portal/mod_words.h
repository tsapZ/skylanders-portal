#pragma once

// Why a mod can't be used, in plain words: what is wrong, then what to do. mod_list.cpp's own words are short and English and
// stay in the log; the Mods pages of the games and of the launcher show these.

#include <string>

namespace skylanders::portal {

// `problem` as mod_list.cpp says it (FoundMod::problem, or what follows ": left out, " in ModPlan::lines), without the full
// stop. Words it doesn't know come back as they are, with one. (Between two mods it names the other one by its id.)
std::string ModProblemText(const std::string& problem, bool german);

}  // namespace skylanders::portal
