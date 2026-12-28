#include "game/addresses.h"

#include <algorithm>
#include <exception>

#include "game/scan.h"
#include "game/sites.h"
#include "rules/types.h"
#include "version.h"

namespace rg {
namespace {

constexpr size_t kSites = static_cast<size_t>(Site::Count);
constexpr uint8_t bit(Game game) { return static_cast<uint8_t>(1 << static_cast<int>(game)); }
constexpr uint8_t kDuo = bit(Game::Duo), kFiveCard = bit(Game::FiveCard), kDice = bit(Game::Dice), kAll = kDuo | kFiveCard | kDice;

// Masked (??): addresses, jumps, sizes of stack frames, places in the game's own structures.
// Not masked on purpose: the places in structures that the mod reads itself (the comments name them). If an update moves one of
// those, the pattern must not match: the mod would read something else there.

// The handler of "the phase has changed" (screen, &game id, bool): twins for cards and dice. The second call removes the rows.
// +158 is the screen's game id.
constexpr const char* kPhaseHandler =
    "48 89 5C 24 08 57 48 83 EC 20 0F B7 02 48 8B DA 48 8B F9 66 39 81 58 01 00 00 75 ?? 45 84 C0 74 ?? E8 ?? ?? ?? ?? "
    "48 8B D3 48 8B CF E8 @@ @@ @@ @@ 48 8B 5C 24 30 48 83 C4 20 5F C3";

constexpr Rule kRules[] = {
    // Parses the compiled markup (document, reader). Hundreds of functions begin like it, so it is found through its only caller,
    // which builds the reader on the stack: data at +20, size at +28, position at +2C.
    {Site::ParseMarkup,
     "48 89 5D 88 48 8B 44 24 ?? 48 89 45 A8 8B 44 24 ?? 89 45 B0 44 89 65 B4 48 8D 55 88 48 8B CE E8 @@ @@ @@ @@ 84 C0",
     "48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57 41 56 41 57 48 83 EC 20 4C 8B FA 48 8B F1 E8 ?? ?? ?? ?? "
     "BD ?? ?? ?? ?? 65 48 8B 04 25 58 00 00 00 48 03 28 BA 10 00 00 00 B9"},

    // Compiles the text of a .css file (text, path, result, 0). +C is the text's size.
    {Site::CompileCss,
     "4C 89 4C 24 20 4C 89 44 24 18 48 89 54 24 10 55 53 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 ?? ?? ?? ?? "
     "B8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 2B E0 C5 F8 29 B4 24 ?? ?? ?? ?? C5 F8 29 BC 24 ?? ?? ?? ?? "
     "C5 78 29 84 24 ?? ?? ?? ?? C5 78 29 8C 24 ?? ?? ?? ?? 48 8B F2 48 8B F9 33 C0 44 8B E8 89 45 ?? 89 45 ?? "
     "48 89 44 24 ?? 48 89 44 24 ?? 89 44 24 ?? 8B 51 0C",
     nullptr},

    // Adds a row to the table's key guide (screen, &game id, &action, &label, off, price, 0). In the screen: +158 the game id,
    // +8 the root element, +170 and +178 stand right before the list of rows; +20 in an element is its list of classes. The size of
    // the frame (30) is not masked either: the guard "a new row" counts the last three arguments from it.
    {Site::AddRow,
     "48 89 5C 24 18 48 89 6C 24 20 56 57 41 54 41 56 41 57 48 83 EC 30 4D 8B F9 4D 8B F0 48 8B F9 0F B7 02 "
     "66 39 81 58 01 00 00 0F 85 ?? ?? ?? ?? 49 8B 01 48 8B 08 48 85 C9 0F 84 ?? ?? ?? ?? 80 39 00 0F 84 ?? ?? ?? ?? "
     "49 8B 00 48 8B 08 48 85 C9 0F 84 ?? ?? ?? ?? 80 39 00 0F 84 ?? ?? ?? ?? 48 83 BF 70 01 00 00 00 0F 84 ?? ?? ?? ?? "
     "48 83 BF 78 01 00 00 00 0F 84 ?? ?? ?? ?? 48 8B 07 48 8B CF FF 90 ?? ?? ?? ?? 48 8B 88 ?? ?? ?? ?? "
     "48 8B 47 08 48 8B 40 20",
     nullptr},

    // Removes all rows of the key guide (screen, &game id): a bare jump. Found through the function that subscribes a table's
    // screen to its messages, as the second handler there. Other screens have such functions, too: see locate().
    {Site::ClearRows,
     "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 55 48 8D 6C 24 ?? 48 81 EC ?? ?? ?? ?? 48 8B F9 48 8B 05 ?? ?? ?? ?? "
     "48 8B 98 ?? ?? ?? ?? 48 8B 8B ?? ?? ?? ?? 48 83 C1 40 4C 8D 05 ?? ?? ?? ?? 84 D2 0F 84 ?? ?? ?? ?? "
     "48 89 7D ?? 4C 89 45 ?? 33 F6 48 89 75 ?? 66 89 75 ?? 48 8D 55 ?? E8 ?? ?? ?? ?? 90 40 88 75 ?? "
     "48 8B 8B ?? ?? ?? ?? 48 83 C1 40 48 89 7D ?? 4C 8D 05 @@ @@ @@ @@",
     "E9 @@ @@ @@ @@"},

    // The first handler that the screen of the card games subscribes.
    {Site::PhaseCards,
     "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 55 48 8D 6C 24 ?? 48 81 EC ?? ?? ?? ?? 48 8B F9 48 8B 05 ?? ?? ?? ?? "
     "48 8B 98 ?? ?? ?? ?? 48 8B 8B ?? ?? ?? ?? 48 83 C1 40 4C 8D 05 @@ @@ @@ @@ 84 D2 0F 84",
     kPhaseHandler},

    // The first handler that the screen of the dice games subscribes.
    {Site::PhaseDice,
     "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 20 55 41 54 41 55 41 56 41 57 48 8D 6C 24 ?? 48 81 EC ?? ?? ?? ?? 4C 8B F1 "
     "48 8B 05 ?? ?? ?? ?? 4C 8B A8 ?? ?? ?? ?? 49 8B 8D ?? ?? ?? ?? 48 83 C1 40 4C 8D 05 @@ @@ @@ @@ 84 D2 0F 84",
     kPhaseHandler},

    // A key was pressed (table, action). In the table: +18 the list of actions (8 bytes each, the code at +4) and +20 its length,
    // +90 the phase, +88 the game with its id at +8.
    {Site::Press,
     "40 53 48 83 EC 20 4C 8B 91 90 00 00 00 48 8B D9 4D 85 D2 74 ?? 44 8B 41 20 33 C0 45 85 C0 74 ?? 4C 8B 49 18 "
     "0F 1F 40 00 0F 1F 84 00 00 00 00 00 41 39 14 C1 48 8D 0C C5 00 00 00 00 74 ?? FF C0 41 3B C0 72 ?? "
     "48 83 C4 20 5B C3 83 F8 FF 74 ?? 42 0F B6 54 09 04 49 8B CA 49 8B 02 FF 50 38 48 8B 05 ?? ?? ?? ?? "
     "C7 43 20 00 00 00 00 48 8B 48 ?? 48 8B 83 88 00 00 00 48 8B 89 ?? ?? ?? ?? 0F B7 50 08",
     nullptr},

    // Updates the table every frame (table, seconds). In the table: +EC the seconds in this phase; the flags from +F9 to +106 stand
    // among those that the mod reads.
    {Site::UpdateTable,
     "40 57 48 83 EC 30 80 B9 FB 00 00 00 00 48 8B F9 48 8B 01 C5 F8 29 74 24 20 C5 F8 28 F1 75 ?? FF 50 40 32 C0 "
     "C5 F8 28 74 24 20 48 83 C4 30 5F C3 FF 50 20 83 BF ?? ?? ?? ?? 00 74 ?? 48 8B 07 48 8B CF C5 F8 28 CE "
     "FF 90 ?? ?? ?? ?? 48 8B 07 48 8B CF FF 50 48 84 C0 75 ?? 38 87 FB 00 00 00 74 ?? 38 87 FD 00 00 00 75 ?? "
     "38 87 F9 00 00 00 75 ?? 38 87 06 01 00 00 75 ?? C7 87 EC 00 00 00 00 00 00 00",
     nullptr},

    // Shows a stick on the screen (interface, &game id, player, number, the stick, a string). The stick: colour at +0, open at +1,
    // number at +2, which of the equal ones at +3.
    {Site::ShowStick,
     "48 89 5C 24 10 44 89 4C 24 20 44 89 44 24 18 55 56 57 41 56 41 57 48 8B EC 48 81 EC ?? ?? ?? ?? 41 8B F1 45 8B F0 "
     "4C 8B FA 48 8B F9 80 79 ?? 00 74 ?? 48 8D 51 ?? 48 8B 45 58 48 89 44 24 30 48 8B 45 50 48 89 44 24 28 "
     "48 8D 45 48 48 89 44 24 20 4C 8D 4D 40 4D 8B C7 E8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 48 8B 1D ?? ?? ?? ?? 48 89 5D 30 "
     "48 8B 03 48 8B CB FF 50 08 90 41 0F B7 07 66 89 45 ?? 44 89 75 ?? 89 75 ?? 48 8B 4D 50 0F B6 01 88 45 ?? "
     "0F B6 41 01 88 45 ?? 0F B6 41 02 88 45 ?? 0F B6 41 03",
     nullptr},

    // Finds elements by a css selector (query, result). The query: +0 the root, +8 the selector, +19 a flag; +8 in the result is
    // the number found.
    {Site::FindElement,
     "48 89 5C 24 20 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 ?? ?? ?? ?? 48 81 EC ?? ?? ?? ?? 48 8B F2 4C 8B E1 "
     "45 33 F6 44 89 72 08 4C 39 31 0F 84 ?? ?? ?? ?? 48 8B 41 08 48 8B 18 48 85 DB 0F 84 ?? ?? ?? ?? "
     "44 38 33 0F 84 ?? ?? ?? ?? 0F B6 51 19",
     nullptr},

    // Sets an element's text (element, text, u8, u8).
    {Site::SetText,
     "48 85 D2 0F 84 ?? ?? ?? ?? 44 88 4C 24 20 44 88 44 24 18 48 89 54 24 10 48 89 4C 24 08 55 53 56 57 "
     "41 54 41 55 41 56 41 57 48 8D AC 24 ?? ?? ?? ?? B8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 2B E0 "
     "41 0F B6 F9 45 0F B6 E8 48 8B F2 48 8B D9 45 33 F6",
     nullptr},

    // Adds a class to an element's list of classes (list, &class id).
    {Site::AddClass,
     "40 53 48 83 EC 20 48 8B 01 48 8B D9 48 8B 88 ?? ?? ?? ?? 48 85 C9 74 ?? 48 83 79 08 00 75 ?? 83 3A 00 74 ?? "
     "48 8B 4B 08 E8 ?? ?? ?? ?? 84 C0 74 ?? 48 8B 4B 08 E8 ?? ?? ?? ?? 48 8B CB 48 83 C4 20 5B E9",
     nullptr},

    // Removes a class from it (list, &class id): looks for the id in the array, then moves the rest down.
    {Site::RemoveClass,
     "48 8B 01 4C 8B CA 4C 8B D9 4C 8B 80 ?? ?? ?? ?? 4D 85 C0 74 ?? 49 83 78 08 00 75 ?? 4C 8B 51 08 45 33 C0 "
     "41 8B 4A 08 85 C9 74 ?? 49 8B 12 45 8B 09 46 3B 0C 82 74 ?? 41 FF C0 44 3B C1 72 ?? C3",
     nullptr},

    // The id of a name, a class for example (&id, name, 1, 0x2FFFF).
    {Site::ClassId,
     "48 89 5C 24 20 44 89 44 24 18 48 89 54 24 10 48 89 4C 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 ?? "
     "48 81 EC ?? ?? ?? ?? 41 8B F9 4C 8B E2 33 DB 89 19 48 85 D2 0F 84 ?? ?? ?? ?? 33 C0 41 BF 01 00 00 00 "
     "BE ?? ?? ?? ?? 49 C7 C5 FF FF FF FF F0 44 0F B1 3D ?? ?? ?? ?? 0F 85",
     nullptr},

    // Changes the label of a row (widget, text). 0x105 is the room for the text on the stack.
    {Site::SetRowLabel,
     "48 89 5C 24 18 48 89 54 24 10 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 ?? ?? ?? ?? 48 81 EC ?? ?? ?? ?? "
     "4C 8B F1 45 33 FF 4C 89 BD ?? ?? ?? ?? 48 C7 85 ?? ?? ?? ?? 05 01 00 00 44 89 BD ?? ?? ?? ?? 44 88 7D ?? "
     "44 89 BD ?? ?? ?? ?? 44 88 7D ?? 48 8B 85 ?? ?? ?? ?? 48 85 C0 74 ?? 44 88 38 8B BD ?? ?? ?? ?? "
     "C7 85 ?? ?? ?? ?? FF FF FF FF 48 8D 5D ?? 48 8B 85 ?? ?? ?? ?? 48 85 C0 48 0F 45 D8",
     nullptr},

    // The number of an action by its name: puts the name into lower case and hashes it. It has a twin with more room for the name
    // (0x801 instead of 0x105) that gives the same numbers.
    {Site::ActionId,
     "48 8B C4 48 89 58 08 48 89 70 10 57 48 81 EC ?? ?? ?? ?? 33 F6 48 89 70 ?? 48 C7 40 ?? 05 01 00 00 89 70 ?? "
     "40 88 74 24 ?? 48 C7 C3 FF FF FF FF 4C 8B C3 49 FF C0 42 80 3C 01 00 75 ?? 89 B4 24 ?? ?? ?? ?? C6 44 24 ?? 00 "
     "48 8B 84 24 ?? ?? ?? ?? 48 85 C0 74 ?? C6 00 00 48 8B D1 48 8D 4C 24 ?? E8",
     nullptr},

    // Parses the text of an .xml file (document, result, text, flags, error), here up to the end of the good way through it. +0 is where
    // the text lies: [r13+0]. +0 in the result is the first element: it comes from +38 of the tree by way of +70 in the document.
    {Site::ParseXml,
     "48 89 5C 24 08 48 89 74 24 20 4C 89 44 24 18 48 89 54 24 10 57 41 54 41 55 41 56 41 57 48 81 EC ?? ?? ?? ?? "
     "45 0F B6 E1 4D 8B E8 4C 8B FA 4C 8B F1 E8 ?? ?? ?? ?? B9 ?? ?? ?? ?? 65 48 8B 04 25 58 00 00 00 4C 8B 10 "
     "BA ?? ?? ?? ?? 42 80 3C 11 00 B9 ?? ?? ?? ?? 74 ?? E8 ?? ?? ?? ?? EB ?? E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 75 ?? "
     "E8 ?? ?? ?? ?? 45 33 C9 45 33 C0 BA 01 00 00 00 B9 ?? ?? ?? ?? FF 15 ?? ?? ?? ?? 48 89 7C 24 ?? 33 F6 48 85 FF 74 ?? "
     "48 89 37 48 89 77 ?? 48 89 77 ?? 48 89 77 ?? 89 77 ?? 48 89 77 ?? 48 89 77 ?? C6 47 ?? 01 48 8D 57 ?? "
     "48 8D 8A ?? ?? ?? ?? 48 89 31 48 89 B2 ?? ?? ?? ?? 48 8D 42 ?? 48 89 02 48 8B C2 48 F7 D8 83 E0 07 48 83 C0 18 "
     "48 03 C2 48 89 42 ?? 48 89 4A ?? 40 88 B7 ?? ?? ?? ?? EB ?? 48 8B FE 48 8B DE 48 89 5C 24 ?? 48 8B CE 48 85 FF 74 ?? "
     "48 8D 4C 24 ?? E8 ?? ?? ?? ?? 48 8B DF 48 89 5C 24 ?? 48 8B CF 41 0F B6 C4 D0 E8 24 01 88 81 ?? ?? ?? ?? 41 80 E4 01 "
     "49 8B 55 00 48 8B CB 74 ?? E8 ?? ?? ?? ?? EB ?? E8 ?? ?? ?? ?? 90 48 8B 43 38 49 89 46 70 49 89 5E ?? 49 8D 4E ?? "
     "E8 ?? ?? ?? ?? 49 89 5E ?? 48 89 74 24 ?? 49 8B CE E8 ?? ?? ?? ?? 49 8D 4E ?? E8 ?? ?? ?? ?? 45 84 E4 74 ?? "
     "49 8B D5 49 8B CE E8 ?? ?? ?? ?? C4 C1 7C 10 46 70 C4 C1 7C 11 07",
     nullptr},
};
static_assert(std::size(kRules) == kSites);

// The mod reads the table, the seats and the sticks by fixed offsets. Each guard is code of the game that uses the same fields; the
// comments name those that the guard is here for. Masked like the sites.
constexpr Guard kGuards[] = {
    // The end of AddRow: the last three arguments, off +80, price +88 and a number +90 from the stack pointer, and the list of rows,
    // screen +180 with its length +188.
    {"key guide fields (a new row)", kAll,
     "C5 FA 10 8C 24 90 00 00 00 48 8B CB E8 ?? ?? ?? ?? 49 8B 17 48 8B 12 48 8B CB E8 ?? ?? ?? ?? 41 B8 FF FF 00 00 48 8B 94 "
     "24 88 00 00 00 48 8B CB E8 ?? ?? ?? ?? 49 8B 16 45 33 C0 48 8B 12 48 8B CB E8 ?? ?? ?? ?? C7 44 24 ?? 00 00 00 00 49 8B "
     "16 41 B9 FF FF 02 00 45 8B C4 48 8B 12 48 8D 4C 24 ?? E8 ?? ?? ?? ?? 45 33 C0 48 8D 54 24 ?? 48 8B CB E8 ?? ?? ?? ?? 48 "
     "89 7B ?? 48 8B CB 80 BC 24 80 00 00 00 00 74 ?? E8 ?? ?? ?? ?? EB ?? E8 ?? ?? ?? ?? 48 81 C7 80 01 00 00 8B 4F 08 8B 47 "
     "?? 3B C1"},
    // A player gets into the list on the screen: "View Hands" is shown as soon as there is one. Screen: their number +1D8. The class that
    // hides goes out of the element's list +20. Twins for cards and dice.
    {"key guide fields (View Hands, cards)", kDuo | kFiveCard,
     "4D 8B C7 0F B7 D3 48 8B 0C C1 E8 ?? ?? ?? ?? FF 87 ?? ?? ?? ?? 83 BF D8 01 00 00 00 76 ?? 48 8B 8F ?? ?? ?? ?? E8 ?? ?? "
     "?? ?? 48 8B 8F ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8B 49 20 E8"},
    {"key guide fields (View Hands, dice)", kDice,
     "4D 8B C6 0F B7 D3 48 8B 0C C1 E8 ?? ?? ?? ?? FF 87 ?? ?? ?? ?? 83 BF D8 01 00 00 00 76 ?? 48 8B 8F ?? ?? ?? ?? E8 ?? ?? "
     "?? ?? 48 8B 8F ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8B 49 20 E8"},
    // The next phase begins: phase +90, turn +C8, first +D0, "the phase is new" +FC.
    {"table fields (a new phase)", kAll,
     "48 8B 8F ?? ?? ?? ?? 8B 87 D0 00 00 00 89 87 C8 00 00 00 48 89 8F 90 00 00 00 C6 87 FC 00 00 00 00 C6 87 ?? ?? ?? ?? 00 "
     "48 8B 01 FF 50"},
    // Are the bets over? Table: seats +38 and their number +40, ante +C0, base +D4, moves made +E0. Seat: taken +18, folded +1E,
    // bet +28, money +30, last action +48.
    {"table fields (the end of the bets)", kAll,
     "48 89 5C 24 ?? 48 89 6C 24 ?? 48 89 74 24 ?? 48 89 7C 24 ?? 41 56 48 8B 51 38 45 33 C9 44 8B 91 ?? ?? ?? ?? 4C 8B F1 8B "
     "41 40 45 8B C2 41 8B FA 41 8B E9 41 8B F1 4C 8B DA 48 8D 1C C2 48 3B D3 74 ?? 49 8B 03 48 8B 48 28 4C 3B C9 49 0F 4D C9 "
     "49 83 C3 08 4C 8B C9 4C 3B DB 75 ?? 4C 8B DA 90 49 8B 0B 83 79 18 00 74 ?? 80 79 1E 00 75 ?? 80 79 48 01 75 ?? 4C 3B 49 "
     "28 7F ?? 41 FF C8 41 8B 86 D4 00 00 00 48 39 41 28 75 ?? FF C5 48 83 79 30 00 74 ?? 80 79 ?? 00 74 ?? 41 FF C8 41 FF CA "
     "FF C6 EB ?? FF CF 41 FF CA 41 FF C8 49 83 C3 08 4C 3B DB 75 ?? 85 ED 75 ?? 41 83 BE E0 00 00 00 00 75 ?? 8B C7 2B C6 83 "
     "F8 01 76 ?? 83 FF 01 76 ?? 45 85 C0 74 ?? 45 85 D2 74 ?? 4D 3B 8E C0 00 00 00"},
    // An opponent decides worse than he could: how good he is, seat +40. "Check is allowed", table +105.
    {"table fields (an opponent's mistakes)", kAll,
     "49 69 47 40 10 27 00 00 48 3B C1 7F ?? C5 F8 2F 35 ?? ?? ?? ?? 76 ?? C6 03 04 EB ?? C5 FA 10 05 ?? ?? ?? ?? C5 F8 2F C6 "
     "76 ?? C6 03 07 EB ?? 80 BE 05 01 00 00 00 0F 94 C0 04 05 88 03"},
    // Table: me +A8, pot +B8, winner +CC.
    {"table fields (the winner takes the pot)", kAll,
     "49 8B 57 ?? 8B 82 CC 00 00 00 3B 42 40 72 ?? 33 DB EB ?? 48 8B C8 48 8B 42 38 48 8B 1C C8 45 33 C0 45 85 ED 74 ?? 48 8B "
     "CA 45 33 D2 44 3B 41 40 72 ?? 33 C0 EB ?? 48 8B 41 38 49 8B 04 02 48 8B D1 44 3B 81 CC 00 00 00 74 ?? 83 78 18 00 74 ?? "
     "80 78 1E 00 75 ?? 4C 8B 5B 28 4C 8B 48 28 4D 3B CB 7E ?? 4D 2B CB 4C 29 89 B8 00 00 00 4C 01 48 30 49 8B 57 ?? 41 FF C0 "
     "49 83 C2 08 48 8B CA 45 3B C5 72 ?? 48 8B 82 B8 00 00 00 48 01 43 30 49 8B 57 ?? 44 8B 8A B8 00 00 00 44 8B 92 ?? ?? ?? "
     "?? 8B 82 A8 00 00 00 39 82 CC 00 00 00"},
    // What the screen is told about every player: his order, seat +3C.
    {"table fields (the players after a round)", kAll,
     "41 8B 46 3C 89 45 ?? C5 FA 7F 45 ?? 49 8B 46 30 48 89 45 ?? 49 8B 47 ?? 44 3B A0 D0 00 00 00 0F 94 45 ?? C6 45 ?? 00 41 "
     "0F B6 46 ?? 88 45 ?? 41 0F B6 46 1E 88 45 ?? 41 0F B6 46 1E 88 45 ?? C6 45 ?? 00"},
    // The marks of cheating: table +102, seat +5D.
    {"table fields (judging an accusation)", kDuo | kFiveCard,
     "49 8B 45 ?? 80 B8 02 01 00 00 00 0F 85 ?? ?? ?? ?? 41 80 7F 5D 00 0F 85 ?? ?? ?? ?? C6 47 ?? 00 48 8B 4C 24 ?? 48 8B 41 "
     "30 48 03 41 28"},
    // The step of dealing, table +151; the number of sticks in the hand, seat +10.
    {"Duo fields (dealing)", kDuo,
     "4C 8B 71 ?? 41 8B B6 C8 00 00 00 45 8B 46 40 41 3B F0 72 ?? 33 FF EB ?? 49 8B 46 38 48 8B 3C F0 45 8B 9E A8 00 00 00 45 "
     "3B D8 72 ?? 45 33 ED EB ?? 49 8B 46 38 4E 8B 2C D8 4C 89 6D ?? 45 8B 96 D0 00 00 00 45 3B D0 72 ?? 45 33 E4 EB ?? 49 8B "
     "46 38 4E 8B 24 D0 4C 89 64 24 ?? 48 85 FF 0F 84 ?? ?? ?? ?? 4D 85 E4 0F 84 ?? ?? ?? ?? 4D 85 ED 0F 84 ?? ?? ?? ?? 41 0F "
     "B6 8E 51 01 00 00 85 C9 0F 84 ?? ?? ?? ?? 83 E9 01 0F 84 ?? ?? ?? ?? 83 E9 01 0F 84 ?? ?? ?? ?? 83 E9 01 0F 84 ?? ?? ?? "
     "?? 83 F9 01 0F 85 ?? ?? ?? ?? 4C 89 7C 24 ?? 4C 8D 25 ?? ?? ?? ?? 4C 89 64 24 ?? 83 7F 10 02"},
    // The hand, seat +8 and +10, 16 bytes a stick; open, stick +1.
    {"Duo fields (the first stick is opened)", kDuo,
     "48 8B 46 38 4C 8B 3C 02 4D 85 FF 0F 84 ?? ?? ?? ?? 41 83 7F 18 00 0F 84 ?? ?? ?? ?? 41 80 7F 1E 00 0F 85 ?? ?? ?? ?? 45 "
     "33 F6 49 8B 7F 08 45 8B 67 10 49 C1 E4 04 4C 03 E7 49 3B FC 0F 84 ?? ?? ?? ?? 0F 1F 00 45 85 F6 0F 85 ?? ?? ?? ?? C6 47 "
     "01 01 48 C7 44 24 ?? 00 00 00 00 48 8D 05 ?? ?? ?? ?? 48 89 44 24 ?? 48 8B 05 ?? ?? ?? ?? 48 8B 48 ?? 48 8B 89 ?? ?? ?? "
     "?? 48 8B 86 88 00 00 00 0F B7 50 08 66 89 55 ?? 48 8D 44 24 ?? 48 89 44 24 ?? 48 89 7C 24 ?? 45 33 C9 45 8B 47 3C 48 8D "
     "55 ?? E8"},
    // Compares the sticks: red +0, number +2.
    {"Duo fields (the value of a hand)", kDuo,
     "48 89 5C 24 ?? 48 8B 11 48 85 D2 74 ?? 44 8B 4A 08 4C 8B 1A 41 FF C9 49 C1 E1 04 4D 03 CB EB ?? 48 8B 41 08 44 8B 48 08 "
     "4C 8B 18 41 FF C9 49 C1 E1 04 4D 03 CB 41 0F B6 51 02 48 8D 1D ?? ?? ?? ?? 41 0F B6 4B 02 8B C2 3A CA 0F 42 C1 0F 47 D1 "
     "44 0F B6 D0 44 0F B6 C2 41 83 FA 04 75 ?? 41 83 F8 09 0F 85 ?? ?? ?? ?? 41 80 3B 00 74 ?? 33 C0 41 38 01"},
    // Who has opened his hand: seat +21.
    {"Duo fields (opening the hands)", kDuo,
     "8B 96 C8 00 00 00 44 8B 46 40 41 3B D0 0F 83 ?? ?? ?? ?? 48 8B 46 38 4C 8B 34 D0 4D 85 F6 0F 84 ?? ?? ?? ?? 0F 1F 44 00 "
     "?? 41 39 7E 18 74 ?? 41 38 7E 1E 75 ?? 41 38 7E 21 74 ?? 8D 42 ?? 33 D2 F7 B6 ?? ?? ?? ?? 89 96 C8 00 00 00"},
    // The step of dealing, table +150; the number of sticks in the hand, seat +10.
    {"Five-Card fields (dealing)", kFiveCard,
     "44 8B 86 C8 00 00 00 44 8B 56 40 45 3B C2 72 ?? 45 33 ED EB ?? 48 8B 46 38 4E 8B 2C C0 44 8B B6 A8 00 00 00 45 3B F2 72 "
     "?? 33 FF EB ?? 48 8B 46 38 4A 8B 3C F0 48 89 BD ?? ?? ?? ?? 44 8B 9E D0 00 00 00 45 3B DA 72 ?? 45 33 FF EB ?? 48 8B 46 "
     "38 4E 8B 3C D8 4C 89 BD ?? ?? ?? ?? 4D 85 ED 0F 84 ?? ?? ?? ?? 4D 85 FF 0F 84 ?? ?? ?? ?? 48 85 FF 0F 84 ?? ?? ?? ?? 0F "
     "B6 8E 50 01 00 00 85 C9 0F 84 ?? ?? ?? ?? 83 E9 01 0F 84 ?? ?? ?? ?? 83 E9 01 0F 84 ?? ?? ?? ?? 83 E9 01 0F 84 ?? ?? ?? "
     "?? 83 F9 01 0F 85 ?? ?? ?? ?? 41 83 7D 10 05"},
    // The hand, seat +8 and +10, 16 bytes a stick.
    {"Five-Card fields (a dealt stick)", kFiveCard,
     "48 03 D2 48 8B 8E ?? ?? ?? ?? 0F B6 04 D1 88 44 24 ?? 0F B6 44 D1 01 88 44 24 ?? 0F B6 44 D1 02 88 44 24 ?? 0F B6 44 D1 "
     "03 88 44 24 ?? 48 C7 44 24 ?? 00 00 00 00 4C 8B 44 D1 08 4C 89 44 24 ?? 4D 3B C6 74 ?? 41 8B 40 ?? 85 C0 78 ?? F0 41 FF "
     "40 10 83 CB 01 89 5C 24 ?? 41 8B D1 48 8D 8E ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 54 24 ?? 49 8D 4D 08 E8 ?? ?? ?? ?? 83 E3 "
     "FE 89 5C 24 ?? 48 8D 4C 24 ?? E8 ?? ?? ?? ?? 41 83 7D 10 05"},
    // Makes the 40 sticks: red +0, open +1, number +2, which of the four +3.
    {"Five-Card fields (the deck)", kFiveCard,
     "8B C3 83 E0 01 4C 89 74 24 ?? 48 89 6C 24 ?? 34 01 88 44 24 20 C6 44 24 21 00 8D 43 04 C1 E8 02 88 44 24 22 0F B6 C3 24 "
     "03 88 44 24 23 4C 89 74 24 ?? 48 89 6C 24 ?? 48 8D 54 24 20 48 8B CF E8 ?? ?? ?? ?? 90 48 8D 4C 24 ?? E8 ?? ?? ?? ?? 90 "
     "48 89 6C 24 ?? FF C3 83 FB 28"},
    // Who has opened his hand: seat +21.
    {"Five-Card fields (opening the hands)", kFiveCard,
     "41 8B 96 C8 00 00 00 45 8B 46 40 41 3B D0 0F 83 ?? ?? ?? ?? 49 8B 46 38 48 8B 3C D0 48 85 FF 0F 84 ?? ?? ?? ?? 0F 1F 00 "
     "39 77 18 74 ?? 40 38 77 1E 75 ?? 40 38 77 21 74 ?? 8D 42 ?? 33 D2 41 F7 B6 ?? ?? ?? ?? 41 89 96 C8 00 00 00"},
    // The sticks shown from now on are whole hands: table +10B.
    {"Five-Card fields (all hands are laid down)", kFiveCard,
     "4C 8B E1 44 88 81 ?? ?? ?? ?? 38 91 0B 01 00 00 0F 84 ?? ?? ?? ?? 88 91 0B 01 00 00 84 D2 74 ?? C6 81 ?? ?? ?? ?? 01 48 "
     "8B 01 FF 90 ?? ?? ?? ?? E9"},
    // The hand, seat +8 and +10, 16 bytes a die; the number, die +2.
    {"dice fields (throwing)", kDice,
     "48 8B 5D 08 8B 7D 10 48 C1 E7 04 48 03 FB 48 3B DF 74 ?? 0F 1F 40 ?? 66 0F 1F 84 00 ?? ?? ?? ?? BA 07 00 00 00 B9 01 00 "
     "00 00 E8 ?? ?? ?? ?? 88 43 02 48 83 C3 10 48 3B DF 75 ?? 48 8B 45 08 48 8D 4C 24 ?? 48 89 44 24 ?? 8B 45 10"},
    // The step of throwing, table +140; who has swapped a die, table +144.
    {"dice fields (a look under the cup)", kDice,
     "84 C0 74 ?? 48 8B CE E8 ?? ?? ?? ?? 44 89 AF 44 01 00 00 BA ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? EB ?? BA ?? ?? ?? ?? 48 8D "
     "0D ?? ?? ?? ?? 8B 5E ?? E8 ?? ?? ?? ?? 89 5C 24 ?? 66 C7 44 24 ?? FF FF 41 B1 05 44 8B C0 8B 56 18 48 8B CF E8 ?? ?? ?? "
     "?? C6 87 40 01 00 00 04"},
};

constexpr const char* kNames[] = {"ParseMarkup", "CompileCss",  "AddRow",  "ClearRows", "PhaseCards",  "PhaseDice", "Press",       "UpdateTable",
                                  "ShowStick",   "FindElement", "SetText", "AddClass",  "RemoveClass", "ClassId",   "SetRowLabel", "ActionId",
                                  "ParseXml"};
static_assert(std::size(kNames) == kSites);

// The games that cannot be played without it.
uint8_t gamesOf(Site site) {
    switch (site) {
        case Site::PhaseCards: return kDuo | kFiveCard;
        case Site::PhaseDice: return kDice;
        case Site::ShowStick: return kFiveCard;
        case Site::ParseXml: return 0;
        default: return kAll;
    }
}

// All that the mod needs is numbered here: the sites, then the guards.
const char* nameAt(size_t n) { return n < kSites ? kNames[n] : kGuards[n - kSites].name; }
uint8_t gamesAt(size_t n) { return n < kSites ? gamesOf(static_cast<Site>(n)) : kGuards[n - kSites].games; }

std::vector<Place> locateAll(const Image& image) {
    std::vector<Place> guards;
    const auto sites = locate(image, &guards);
    guards.insert(guards.begin(), sites.begin(), sites.end());
    return guards;
}

Addresses resultOf(const std::vector<Place>& places) {
    Addresses result;
    uint8_t lost = 0;
    for (size_t n = 0; n < places.size(); ++n) {
        if (places[n].matches == 1) {
            if (n < kSites) result.rva[n] = places[n].rva;
            continue;
        }
        result.missing.emplace_back(nameAt(n));
        lost |= gamesAt(n);
    }
    result.games = kAll & ~lost;
    result.usable = result.games != 0;
    return result;
}

// Is this the file of the exe that runs? Then it has everything that memory has, at the same places. And that has to be most of what
// the mod needs: other mods change a place or two, while code that is still packed has nothing to compare the file with.
bool sameExe(const std::vector<Place>& memory, const std::vector<Place>& file) {
    size_t same = 0;
    for (size_t n = 0; n < memory.size(); ++n) {
        if (memory[n].matches != 1) continue;
        if (file[n].matches != 1 || file[n].rva != memory[n].rva) return false;
        ++same;
    }
    return same > memory.size() / 2;
}

}  // namespace

std::span<const Rule> rules() { return kRules; }
std::span<const Guard> guards() { return kGuards; }

std::string whyMissing(std::string_view exeVersion, FileSearch file) {
    const bool known = exeVersion == RG_GAME_EXE;
    const std::string updated = "The game has probably been updated: this version of the mod is made for CrimsonDesert.exe " RG_GAME_EXE;
    if (file == FileSearch::Done)   // then no mod that changes the game in memory is to blame
        return known ? "The game's file has probably been changed: it does not have the place either, though its version is the right one"
                     : updated + ". The game's file does not have the place either";
    const std::string why = known ? "Another mod has probably changed the same place in the game's code: this version of the game is the right one"
                                  : updated + ". It can also be another mod that changes the same place in the game's code";
    return why + (file == FileSearch::Different ? ". The game's file does not match the running game well enough, so nothing is taken from it"
                                                : ". The game's file could not be read to look there");
}

const char* nameOf(Site site) { return site < Site::Count ? kNames[static_cast<size_t>(site)] : "?"; }

std::array<Place, kSites> locate(const Image& image, std::vector<Place>* guardPlaces) {
    std::vector<Pattern> codes;
    for (const Rule& rule : kRules) codes.emplace_back(rule.code);
    for (const Guard& guard : kGuards) codes.emplace_back(guard.code);
    const std::vector<std::vector<uint32_t>> found = scan(image, codes);

    if (guardPlaces) {
        guardPlaces->clear();
        for (size_t n = kSites; n < found.size(); ++n) guardPlaces->push_back({found[n].empty() ? 0 : found[n][0], found[n].size()});
    }
    std::array<Place, kSites> places;
    const auto add = [&](Site site, uint32_t rva) {
        Place& place = places[static_cast<size_t>(site)];
        if (!place.matches++) place.rva = rva;
    };
    std::vector<uint32_t> jumps;     // ClearRows has to wait for the phase handlers
    std::vector<uint32_t> removers;  // what they call to remove the rows
    for (size_t n = 0; n < kSites; ++n) {
        const Site site = kRules[n].site;
        if (!kRules[n].target) {
            for (const uint32_t rva : found[n]) add(site, rva);
            continue;
        }
        const Pattern target(kRules[n].target);
        for (const uint32_t from : found[n]) {
            const auto rva = linked(image, from, codes[n]);
            if (!rva || !matches(image, *rva, target)) continue;
            if (site == Site::ClearRows) {
                jumps.push_back(*rva);
                continue;
            }
            add(site, *rva);
            if (site != Site::PhaseCards && site != Site::PhaseDice) continue;
            if (const auto remover = linked(image, *rva, target)) removers.push_back(*remover);
        }
    }
    const Pattern jump(kRules[static_cast<size_t>(Site::ClearRows)].target);
    for (const uint32_t rva : jumps) {
        const auto to = linked(image, rva, jump);
        if (to && std::ranges::find(removers, *to) != removers.end()) add(Site::ClearRows, rva);
    }
    return places;
}

Addresses resolve(const Image& image) { return resultOf(locateAll(image)); }

Addresses resolve(const Image& memory, const ReadExe& read) {
    constexpr size_t kMoved = 32;   // a hook moves away fewer bytes from the start of a function
    std::vector<Place> places = locateAll(memory), inFile;
    Addresses result = resultOf(places);
    if (result.missing.empty()) return result;
    result.file = FileSearch::Unreadable;
    try {
        std::vector<uint8_t> storage;   // freed as soon as the search is over
        Image file;
        if (!read(storage, file)) return result;
        inFile = locateAll(file);
    } catch (const std::exception&) {   // no room for it: the mod goes on without the file
        return result;
    }
    result.file = FileSearch::Different;
    if (!sameExe(places, inFile)) return result;
    std::vector<std::string> fromFile;
    for (size_t n = 0; n < places.size(); ++n) {
        if (places[n].matches == 1 || inFile[n].matches != 1) continue;
        if (!inCode(memory, inFile[n].rva, kMoved)) return result;   // it can be neither called nor hooked there
        places[n] = inFile[n];   // also if memory has several: the file tells the game's own from the copies
        fromFile.emplace_back(nameAt(n));
    }
    result = resultOf(places);
    result.file = FileSearch::Done;
    result.fromFile = std::move(fromFile);
    return result;
}

}  // namespace rg
