#pragma once
// Easter egg: a lightning kill now and then says it in the kill feed, in
// German only (a quote from the player, 2026-12-17). Rare so it surprises.
namespace BlitzEgg {
constexpr int ONE_IN = 50;
constexpr const char* LINE = "SOLL DICH DER BLITZ BEIM SCHEISSEN TREFFEN";
// roll: any non-negative random int (rand()).
inline bool fires(bool german, bool lightningKill, int roll) {
    return german && lightningKill && roll % ONE_IN == 0;
}
}  // namespace BlitzEgg
