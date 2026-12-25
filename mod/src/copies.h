#pragma once
// The mod can get into the game twice, from bin64 and from the folder of another loader. Only one copy may work: two would show two rows
// and bet twice. Those from 1.1.0 on agree by firstCopy(). 1.0.0 knows nothing of it and steps aside for nobody, so the others do.

namespace rg {

bool firstCopy();   // true for only one caller in the game's process
bool oldCopy();     // 1.0.0 is in the game. It may also come later: a loader brings the mods in one after another

}  // namespace rg
