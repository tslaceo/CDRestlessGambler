# Restless Gambler - Changelog

## 1.2.1

For the same version of the game, 2.07.03.

- Improved mod compatibility, now does not conflict with Map Overlays Framework: the satellite map no longer disappears.
  This mod now makes its changes three seconds after it is loaded, when the other mods have made theirs.

## 1.2.0

For the same version of the game, 2.07.03.

- Autoplay is on D-pad down (F on the keyboard) instead of L2 / S. Those two belong to Deceiver's Fedora, and using the
  hat at the table turned autoplay on.
- A settings file, `RestlessGambler.ini` in `bin64`: choose another button for autoplay, or remove autoplay. The mod
  creates the file when the game starts and never overwrites it.

## 1.1.1

For the same version of the game, 2.07.03.

- Works beside Outfit Manager: its Outfits tab no longer disappears from the gear wheel. Other mods that change the
  game's interface in the same way should get along with this one better too.

## 1.1.0

For the same version of the game, 2.07.03.

- Works beside more mods. When another one has changed the same place in the game's code, this mod now finds the place
  in the game's file and works on top of the change, where 1.0.0 switched itself off. The log names such places.
- Two copies of the mod in different folders no longer get in each other's way: only one of them works. When you update,
  replace the old file all the same: beside a forgotten 1.0.0 this version steps aside and lets the old one work.
- The row "Autoplay" is in Russian ("Автоплей") or Korean ("자동 플레이") when the game is. In the game's other languages it
  stays in English.
- Between rounds the row "Autoplay" stands between Start and Back, not above Start.

## 1.0.0

The first release, for Crimson Desert 2.07.03.

- Advice in Duo, Five-Card and Banker's Dice: on your turn the row of the best move is lit in the game's own list of
  keys, with your chance to win the pot. It comes from what is visible at the table and how the opponents bet; their
  hidden cards and dice are not read.
- Accuse is lit while an opponent who cheated can be caught.
- Autoplay on L2 / S: it makes the advised moves, presses Start and accuses cheaters. It bets your character's own
  silver and can lose all that you brought to the table. Any move you press yourself turns it off.
- An archive for Vortex, or to extract into the game folder. The loader is inside.
