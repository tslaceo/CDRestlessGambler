#pragma once
// How things are called in the journal.
#include <cstdint>
#include <span>
#include <string>

#include "keys.h"
#include "table/view.h"

namespace rg {

const char* nameOf(Game);
const char* nameOf(Phase);
const char* nameOf(Move);
const char* nameOf(Key);
std::string moneyText(int64_t copper);                         // 1250 -> "12.50"
std::string cardsText(Game, std::span<const uint8_t> cards);   // "red 3, yellow 8"; dice: "4 5 6"
std::string seatText(const TableView&, int seat);              // "Kliff" or "seat 2"

}  // namespace rg
