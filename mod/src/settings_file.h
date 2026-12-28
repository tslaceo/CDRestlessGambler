#pragma once
// RestlessGambler.ini, beside the journal.
#include <string>

#include "settings.h"

namespace rg {

class Journal;

// Makes the file if there is none, and never writes to one that is there. Without it the defaults are used. The journal is told what
// went wrong and which settings are in force.
Settings loadSettings(const std::wstring& dir, Journal&);

}  // namespace rg
