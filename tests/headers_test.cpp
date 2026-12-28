// Every header compiles together with the others, and the small inline functions do what they say.
#include "advice/master.h"
#include "advice/round.h"
#include "advice/worlds.h"
#include "autoplay.h"
#include "check.h"
#include "game/addresses.h"
#include "game/image.h"
#include "game/key_map.h"
#include "game/markup.h"
#include "journal.h"
#include "keys.h"
#include "own_key.h"
#include "player.h"
#include "plugin.h"
#include "rules/bets.h"
#include "rules/hands.h"
#include "rules/types.h"
#include "screen.h"
#include "settings.h"
#include "settings_file.h"
#include "table/cheat.h"
#include "table/reader.h"
#include "table/view.h"
#include "version.h"

using namespace rg;

TEST(moves_and_keys_round_trip) {
    for (int i = 0; i < kMoves; ++i) {
        const Move move = static_cast<Move>(i);
        CHECK(keyOf(move) != Key::None);
        CHECK_EQ(moveOf(keyOf(move)), move);
    }
    CHECK_EQ(keyOf(NoMove), Key::None);
    for (Key key : {Key::None, Key::Start, Key::Back, Key::Accuse, Key::Other}) CHECK_EQ(moveOf(key), NoMove);
}

TEST(action_names) {
    CHECK_EQ(actionOf(Key::Check), "CardMiniGameButtonRB");
    CHECK_EQ(actionOf(Key::Call), "CardMiniGameButtonA");
    CHECK_EQ(actionOf(Key::Raise), "CardMiniGameButtonY");
    CHECK_EQ(actionOf(Key::Half), "CardMiniGameButtonX");
    CHECK_EQ(actionOf(Key::AllIn), "CardMiniGameButtonRT");
    CHECK_EQ(actionOf(Key::Fold), "CardMiniGameButtonB");
    CHECK_EQ(actionOf(Key::Back), "CardMiniGameButtonB");
    CHECK_EQ(actionOf(Key::Start), "CardMiniGameButtonAPress");
    CHECK_EQ(actionOf(Key::Accuse), "CardMiniGameButtonYPress");
    CHECK_EQ(actionOf(Key::None), "");
    CHECK_EQ(actionOf(Key::Other), "");
}

TEST(rng_repeats_for_the_same_seed) {
    Rng a{42}, b{42}, other{43};
    int equalToOther = 0;
    for (int i = 0; i < 1000; ++i) {
        const uint32_t n = a.below(1000);
        CHECK_EQ(n, b.below(1000));
        CHECK(n < 1000);
        equalToOther += n == other.below(1000);
        const double x = a.unit();
        CHECK(x == b.unit());
        CHECK(x >= 0 && x < 1);
        other.unit();
    }
    CHECK(equalToOther < 20);
}

TEST(rng_is_splitmix64) {   // its first number for seed 0 is 0xE220A8397B1DCDAF
    CHECK_EQ(Rng{0}.below(1u << 16), 0xE220u);
    CHECK_NEAR(Rng{0}.unit(), 0xE220A8397B1DCDAFp-64, 1e-15);
}

TEST(action_names_back_to_keys) {
    using namespace rg;
    for (const Key key : {Key::Check, Key::Call, Key::Raise, Key::Half, Key::AllIn, Key::Fold, Key::Start, Key::Accuse})
        CHECK(keyOf(actionOf(key), true) == key);
    CHECK(keyOf("CardMiniGameButtonB", false) == Key::Back);
    for (const char* other : {"CardMiniGamePressLB", "CardMiniGamePressLT", "RestlessGamblerAutoplay", ""}) CHECK(keyOf(other, true) == Key::Other);
}
