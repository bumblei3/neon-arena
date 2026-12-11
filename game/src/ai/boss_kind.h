// boss_kind.h - Which boss a boss wave brings (pure)
//
// Boss waves come every 5th wave and take turns: wave 5 Warden (the
// four-phase shooter), 10 Juggernaut (charger, juggernaut.h), 15 Hive
// (summoner, hive.h), 20 Warden, ...
#pragma once

enum class BossKind { WARDEN = 0, JUGGERNAUT = 1, HIVE = 2 };

inline BossKind bossKindForWave(int wave) {
    static const BossKind order[] = {BossKind::WARDEN, BossKind::JUGGERNAUT, BossKind::HIVE};
    constexpr int n = sizeof(order) / sizeof(order[0]);
    const int i = wave / 5 - 1;
    return order[((i % n) + n) % n];
}

inline const char* bossKindName(BossKind k) {
    switch (k) {
        case BossKind::JUGGERNAUT: return "JUGGERNAUT";
        case BossKind::HIVE: return "HIVE";
        case BossKind::WARDEN: default: return "WARDEN";
    }
}
