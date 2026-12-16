#pragma once

#include "core/user_paths.h"
#include "gameplay/run_results.h"
// savegame.h - Spielstand speichern und laden
#include <string>

class Game;

// Savegame Format Version (für Kompatibilität)
// 2: bots also carry hiveDrone + droneLife (the Hive boss's drones).
// Version 1 files still load (their drones become plain bots).
constexpr int SAVEGAME_VERSION = 2;
constexpr const char* SAVEGAME_MAGIC = "NEONARENA";

class SavegameManager {
public:
    // Prüft ob ein Savegame existiert
    static bool exists(const std::string& path = UserPaths::file("savegame.dat"));

    // Speichert den aktuellen Spielstand
    static bool save(const Game& game, const std::string& path = UserPaths::file("savegame.dat"));

    // Lädt einen Spielstand
    static bool load(Game& game, const std::string& path = UserPaths::file("savegame.dat"));

    // Löscht das Savegame
    // Numbers of the saved run (gameplay/run_results.h). False for saves
    // from before 2026-12-17, which do not have them.
    static bool readRun(RunResults::Run& run, const std::string& path = UserPaths::file("savegame.dat"));

    static bool remove(const std::string& path = UserPaths::file("savegame.dat"));

    // Letzte Fehlermeldung
    static const std::string& getLastError();
    static void clearError();

private:
    static std::string lastError_;
};
