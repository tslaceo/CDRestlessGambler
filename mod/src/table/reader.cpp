// The table's layout in CrimsonDesert.exe 1.0.0.4090. It is the same for the three games, except for the hand and the step.
#include "table/reader.h"

#include <cstring>

namespace rg {
namespace {

// The table.
constexpr size_t kActions = 0x18;       // -> the actions the player can take now, 8 bytes each
constexpr size_t kActionCount = 0x20;
constexpr size_t kSeatList = 0x38;      // -> pointers to the seats
constexpr size_t kSeatCount = 0x40;
constexpr size_t kGame = 0x88;          // -> the game this table belongs to; its id is at +8
constexpr size_t kPhase = 0x90;         // -> the phase; its class tells which one
constexpr size_t kMe = 0xA8;            // the player's seat
constexpr size_t kPot = 0xB8;
constexpr size_t kAnte = 0xC0;          // grows after a replay
constexpr size_t kTurn = 0xC8;          // whose turn: to get sticks, to throw, to bet, to open
constexpr size_t kWinner = 0xCC;        // known when the opening begins; stays after a cheat is caught
constexpr size_t kFirst = 0xD0;         // who deals and moves first
constexpr size_t kBase = 0xD4;          // the ante before any replay
constexpr size_t kMovesMade = 0xE0;     // made in this betting; on its first frame still the number of the deal
constexpr size_t kPhaseTime = 0xEC;     // seconds in this phase or turn
constexpr size_t kPhaseIsNew = 0xFC;    // 1 for a frame: the phase has changed, but not begun; turn, step and marks are old
constexpr size_t kCheatMark = 0x102;    // cards: the dealer, or the one who opens, is cheating
constexpr size_t kCanCheck = 0x105;
constexpr size_t kDiceCheater = 0x144;  // dice: who has just swapped his third die, -1 nobody

// A seat.
constexpr size_t kHand = 0x08;          // -> sticks or dice, 16 bytes each
constexpr size_t kHandCount = 0x10;
constexpr size_t kTaken = 0x18;         // the character who sits here; 0: nobody, or he has left
constexpr size_t kFolded = 0x1E;
constexpr size_t kOpened = 0x21;        // has turned his hand over in this round
constexpr size_t kBet = 0x28;
constexpr size_t kMoney = 0x30;
constexpr size_t kOrder = 0x3C;         // the player 0, his opponents 1, 2, 3 without gaps
constexpr size_t kMind = 0x40;          // how often he decides well, percent
constexpr size_t kAct = 0x48;           // his last action
constexpr size_t kFalseOpen = 0x5D;     // cheated when he opened; Five-Card does not clear it for the next round

// A stick or a die.
constexpr size_t kRed = 0, kOpen = 1, kNumber = 2, kWhich = 3;   // kWhich: Five-Card, which of the four equal ones
constexpr size_t kPieceSize = 16;

struct Layout {
    std::string_view table, phases;     // parts of the class names
    Game game;
    size_t step;                        // step of dealing or throwing
    uint32_t hand;                      // sticks or dice in a full hand
};
constexpr Layout kLayouts[] = {
    {"CardSeotda", "Seotda", Game::Duo, 0x151, 2},
    {"JitgoTtaeng", "JitgoTtaeng", Game::FiveCard, 0x150, 5},
    {"DiceCeeLo", "CeeLo", Game::Dice, 0x140, 3},
};

struct PhaseName {
    std::string_view name;
    Phase phase;
};
constexpr PhaseName kPhases[] = {
    {"Ready", Phase::Ready}, {"Deal", Phase::Deal}, {"RollDice", Phase::Roll}, {"Bet", Phase::Bet}, {"Open", Phase::Open},
    {"DiceOpen", Phase::Open}, {"TryCatchFake", Phase::Caught}, {"Result", Phase::Result}, {"Regame", Phase::Regame}, {"GameEnd", Phase::GameEnd},
};

constexpr Move kMoves[] = {Call, Check, Half, Raise, AllIn, Fold, NoMove};   // by the game's number of the action

constexpr uint32_t kMaxActions = 32;    // far more than a turn ever has
constexpr uint8_t kNoCard = 0xFF;

template <class T>
T at(const void* object, size_t offset) {
    T value;
    std::memcpy(&value, static_cast<const char*>(object) + offset, sizeof value);
    return value;
}
const void* pointer(const void* object, size_t offset) { return at<const void*>(object, offset); }

// "CardSeotda" from ".?AVIScriptFunctions_MiniGameData_CardSeotda@gameClientScript@pa@@"
std::string_view after(std::string_view rtti, std::string_view common) {
    const size_t start = rtti.find(common);
    if (start == std::string_view::npos) return {};
    rtti.remove_prefix(start + common.size());
    return rtti.substr(0, rtti.find('@'));
}

const Layout* layoutOf(std::string_view rtti) {
    const std::string_view name = after(rtti, "MiniGameData_");
    for (const Layout& layout : kLayouts)
        if (name == layout.table) return &layout;
    return nullptr;
}

Phase phaseOf(std::string_view rtti, const Layout& layout) {
    std::string_view name = after(rtti, "MiniGamePhaseData_");
    const std::string_view family = name.starts_with(layout.phases) ? layout.phases : "Common";   // some phases serve several games
    if (!name.starts_with(family)) return Phase::Other;
    name.remove_prefix(family.size());
    for (const PhaseName& known : kPhases)
        if (name == known.name) return known.phase;
    return Phase::Other;
}

int8_t seatNumber(int32_t number) { return static_cast<int8_t>(number >= 0 && number < kSeats ? number : -1); }

// The number of a stick or a die as in rules/hands.h, or kNoCard: a die not thrown yet is zero.
uint8_t cardOf(Game game, const void* piece) {
    const int number = at<uint8_t>(piece, kNumber);
    if (game == Game::Dice) return static_cast<uint8_t>(number >= 1 && number <= 6 ? number : kNoCard);
    const int kind = at<uint8_t>(piece, game == Game::Duo ? kRed : kWhich), kinds = game == Game::Duo ? 2 : 4;
    return static_cast<uint8_t>(number >= 1 && number <= 10 && kind < kinds ? (number - 1) * kinds + kind : kNoCard);
}

// What everybody sees of a hand. Of a hidden stick only its "open" byte is read, a hidden die and a Five-Card hand not at all.
void readOpen(Game game, const char* hand, uint32_t count, Seat& seat) {
    if (game == Game::FiveCard) return;   // its "open" byte is not the stick on the screen: see ShownSticks
    if (game == Game::Dice && count < 2) return;
    const uint32_t looked = game == Game::Dice ? 2 : count;
    for (uint32_t i = 0; i < looked && seat.openCount < seat.open.size(); ++i) {
        const char* piece = hand + i * kPieceSize;
        if (game == Game::Duo && at<uint8_t>(piece, kOpen) != 1) continue;
        const uint8_t card = cardOf(game, piece);
        if (card != kNoCard) seat.open[seat.openCount++] = card;
    }
    if (game == Game::Dice && seat.openCount < 2) seat.openCount = 0;
}

void readMine(Game game, const char* hand, uint32_t count, TableView& view) {
    for (uint32_t i = 0; i < count; ++i) {
        view.mine[i] = cardOf(game, hand + i * kPieceSize);
        if (view.mine[i] == kNoCard) return;
    }
    view.mineCount = static_cast<uint8_t>(count);
}

bool read(const void* table, const ClassNames& names, TableView& view, CheatMarks& marks) {
    if (!table) return false;
    const Layout* layout = layoutOf(names.of(table));
    if (!layout) return false;
    const void* const game = pointer(table, kGame);
    const void* const phase = pointer(table, kPhase);
    const void* const seats = pointer(table, kSeatList);
    const uint32_t seatCount = at<uint32_t>(table, kSeatCount);
    if (!game || !phase || !seats || seatCount > kSeats) return false;

    view.game = layout->game;
    view.gameId = at<uint16_t>(game, 0x8);
    view.phase = phaseOf(names.of(phase), *layout);
    view.phaseTime = at<float>(table, kPhaseTime);
    view.step = at<uint8_t>(table, layout->step);
    view.me = seatNumber(at<int32_t>(table, kMe));
    view.turn = seatNumber(at<int32_t>(table, kTurn));
    view.first = seatNumber(at<int32_t>(table, kFirst));
    view.winner = view.phase == Phase::Result ? seatNumber(at<int32_t>(table, kWinner)) : int8_t{-1};
    view.canCheck = at<uint8_t>(table, kCanCheck) != 0;
    view.fresh = at<uint32_t>(table, kMovesMade) == 0;
    view.pot = at<int64_t>(table, kPot);
    view.ante = at<int64_t>(table, kAnte);
    view.base = at<uint32_t>(table, kBase);
    if (view.me < 0 || static_cast<uint32_t>(view.me) >= seatCount) return false;

    const bool cards = layout->game != Game::Dice, begun = at<uint8_t>(table, kPhaseIsNew) == 0;
    if (begun && cards) marks.table = at<uint8_t>(table, kCheatMark) != 0;
    if (begun && !cards) marks.dice = seatNumber(at<int32_t>(table, kDiceCheater));

    for (uint32_t i = 0; i < seatCount; ++i) {
        const void* const from = pointer(seats, i * sizeof(void*));
        if (!from || !at<uint32_t>(from, kTaken)) continue;
        Seat& seat = view.seats[i];
        seat.here = true;
        seat.folded = at<uint8_t>(from, kFolded) != 0;
        seat.money = at<int64_t>(from, kMoney);
        seat.bet = at<int64_t>(from, kBet);
        const uint8_t act = at<uint8_t>(from, kAct);
        seat.act = act < std::size(kMoves) ? kMoves[act] : NoMove;
        seat.mind = at<int32_t>(from, kMind);
        seat.order = at<uint32_t>(from, kOrder);
        if (begun && cards) marks.seat[i] = at<uint8_t>(from, kOpened) && at<uint8_t>(from, kFalseOpen);

        const uint32_t count = at<uint32_t>(from, kHandCount);
        const char* const hand = static_cast<const char*>(pointer(from, kHand));
        if (count > layout->hand || (count && !hand)) return false;
        // The numbers of the dice are there from step 1 on, while they still roll before everybody's eyes.
        const bool rolling = view.phase == Phase::Roll && view.turn == static_cast<int>(i) && view.step < 3;
        if (rolling) continue;
        readOpen(layout->game, hand, count, seat);
        if (view.me == static_cast<int>(i)) readMine(layout->game, hand, count, view);
    }
    return true;
}

}  // namespace

bool readTable(const void* table, const ClassNames& names, TableView& view, CheatMarks& marks) {
    view = {};
    marks = {};
    if (read(table, names, view, marks)) return true;
    view = {};
    marks = {};
    return false;
}

std::vector<ListedAction> listed(const void* table) {
    std::vector<ListedAction> actions;
    if (!table) return actions;
    const void* const list = pointer(table, kActions);
    const uint32_t count = at<uint32_t>(table, kActionCount);
    if (!list || count > kMaxActions) return actions;
    for (uint32_t i = 0; i < count; ++i) actions.push_back({at<uint32_t>(list, i * 8), at<uint8_t>(list, i * 8 + 4)});
    return actions;
}

void ShownSticks::clear() { *this = {}; }

// During the bets the game shows one stick of an opponent, as number 0. What is known stays.
void ShownSticks::show(uint32_t order, uint32_t index, const uint8_t* stick) {
    if (order == new_ && index != 0) known_[order] = false;   // number 0 was the beginning of a whole hand
    new_ = 0;
    if (!stick || index != 0 || order == 0 || order >= card_.size() || known_[order]) return;
    const uint8_t card = cardOf(Game::FiveCard, stick);
    if (card == kNoCard) return;
    card_[order] = card;
    known_[order] = true;
    new_ = order;
}

void ShownSticks::fill(TableView& view) const {
    if (view.game != Game::FiveCard) return;
    for (Seat& seat : view.seats) {
        if (!seat.here || seat.order >= known_.size() || !known_[seat.order]) continue;
        seat.open[0] = card_[seat.order];
        seat.openCount = 1;
    }
}

bool sameRound(const TableView& before, const TableView& now) {
    if (now.gameId != before.gameId || now.me != before.me || now.base != before.base || now.pot == 0) return false;
    for (int i = 0; i < kSeats; ++i) {
        const Seat &a = before.seats[i], &b = now.seats[i];
        if (a.here != b.here || a.mind != b.mind || b.bet < a.bet || a.money + a.bet != b.money + b.bet) return false;
    }
    return true;
}

Bets betsOf(const TableView& view) {
    Bets bets;
    bets.pot = view.pot;
    bets.ante = view.ante;
    bets.base = view.base;
    bets.canCheck = view.canCheck;
    bets.fresh = view.fresh;
    bets.turn = view.turn < 0 ? 0 : view.turn;   // always a seat while the bets go on
    for (int i = 0; i < kSeats; ++i) {
        const Seat& seat = view.seats[i];
        bets.bet[i] = seat.bet;
        bets.money[i] = seat.money;
        bets.act[i] = seat.act;
        if (!seat.here || seat.folded) bets.out |= static_cast<SeatMask>(1 << i);
    }
    return bets;
}

}  // namespace rg
