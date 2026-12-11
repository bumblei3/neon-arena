#include "gameplay/wave_editor.h"
#include "gameplay/wave_config.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>

std::vector<WaveEditor::WaveConfigEntry> WaveEditor::entries;
WaveEditor::GlobalConfig WaveEditor::global;

const char* WaveEditor::MODIFIER_NAMES[] = {
    "NONE", "SPEED_BOOST", "SHIELD", "REGENERATION", "SPLITTER",
    "FROST", "FRENZY", "VAMPIRE", "TIMELAPSE"
};
const uint32_t WaveEditor::MODIFIER_VALUES[] = {
    0, 1, 2, 4, 8, 16, 32, 64, 128
};
const int WaveEditor::MODIFIER_COUNT = 9;

// === Defaults ===

// Seed an entry from the same formula the game spawns from when a wave is
// not overridden. Entry multipliers are factors on top of the balanced
// per-bot stats, so the neutral default is 1.0: editing one field of a
// wave (e.g. botCount) must not also change its HP, speed or modifiers.
static WaveEditor::WaveConfigEntry defaultEntry(int w) {
    const WaveConfig cfg = ::generateWaveConfig(w);
    WaveEditor::WaveConfigEntry e;
    e.wave = w;
    e.botCount = cfg.baseBotCount;
    e.healthMultiplier = 1.0f;
    e.speedMultiplier = 1.0f;
    e.isBoss = cfg.isBossWave;
    e.bossCount = cfg.bossCount;
    e.minionCount = cfg.minionCount;
    e.modifiers = static_cast<uint32_t>(cfg.modifiers);
    return e;
}

void WaveEditor::loadDefaults() {
    entries.clear();
    for (int w = 1; w <= global.totalWaves; w++) {
        WaveConfigEntry e = defaultEntry(w);
        if (e.botCount > global.maxBots) e.botCount = global.maxBots;
        entries.push_back(e);
    }
}

// === Lookup ===

int WaveEditor::findEntry(int wave) {
    for (int i = 0; i < (int)entries.size(); i++) {
        if (entries[i].wave == wave) return i;
    }
    return -1;
}

void WaveEditor::applyEntry(WaveConfig& config, const WaveConfigEntry& e) {
    config.baseBotCount = e.botCount;
    config.isBossWave = e.isBoss;
    config.bossCount = e.bossCount;
    config.minionCount = e.minionCount;
    config.modifiers = static_cast<EnemyModifier>(e.modifiers);
    // Entry multipliers are factors on top of the balanced per-bot stats
    // (wave_system.cpp multiplies them in); the formula healthMultiplier
    // field stays untouched so unedited waves play exactly as before.
    config.healthFactor = e.healthMultiplier;
    config.speedFactor = e.speedMultiplier;
}

WaveConfig WaveEditor::configWithOverrides(int wave) {
    WaveConfig config = ::generateWaveConfig(wave);
    int idx = findEntry(wave);
    if (idx >= 0 && entries[idx].overridden) {
        applyEntry(config, entries[idx]);
    }
    return config;
}

void WaveEditor::clampEntry(WaveConfigEntry& e) {
    if (e.botCount < 0) e.botCount = 0;
    if (e.botCount > global.maxBots) e.botCount = global.maxBots;
    if (e.healthMultiplier < 0.1f) e.healthMultiplier = 0.1f;
    if (e.speedMultiplier < 0.1f) e.speedMultiplier = 0.1f;
    if (e.bossCount < 0) e.bossCount = 0;
    if (e.minionCount < 0) e.minionCount = 0;
}

// === Generation ===

int WaveEditor::generateWaveConfig(int currentWave) {
    int idx = findEntry(currentWave);
    if (idx >= 0) return entries[idx].botCount;
    return currentWave + 1;
}

// === Editor UI ===

// === Interactive Commands ===

void WaveEditor::cmdSet(int wave, const char* field, const char* value) {
    int idx = findEntry(wave);
    if (idx < 0) {
        printf("Wave %d not found. Use 'add %d' first.\n", wave, wave);
        return;
    }
    
    auto& e = entries[idx];
    
    if (strcmp(field, "botCount") == 0) e.botCount = atoi(value);
    else if (strcmp(field, "healthMult") == 0) e.healthMultiplier = (float)atof(value);
    else if (strcmp(field, "speedMult") == 0) e.speedMultiplier = (float)atof(value);
    else if (strcmp(field, "isBoss") == 0) e.isBoss = (strcmp(value, "true") == 0 || strcmp(value, "1") == 0);
    else if (strcmp(field, "bossCount") == 0) e.bossCount = atoi(value);
    else if (strcmp(field, "minions") == 0) e.minionCount = atoi(value);
    else if (strcmp(field, "modifiers") == 0) e.modifiers = stringToModifierFlags(value);
    else {
        printf("Unknown field: %s\n", field);
        return;
    }
    
    clampEntry(e);
    e.overridden = true;
    printf("Wave %d: %s = %s\n", wave, field, value);
}

void WaveEditor::cmdAdd(int wave) {
    if (findEntry(wave) >= 0) {
        printf("Wave %d already exists.\n", wave);
        return;
    }
    
    WaveConfigEntry e = defaultEntry(wave);
    if (e.botCount > global.maxBots) e.botCount = global.maxBots;
    e.overridden = true;
    
    entries.push_back(e);
    
    // Sort by wave number
    std::sort(entries.begin(), entries.end(), [](const WaveConfigEntry& a, const WaveConfigEntry& b) {
        return a.wave < b.wave;
    });
    
    printf("Added wave %d.\n", wave);
}

void WaveEditor::cmdRemove(int wave) {
    int idx = findEntry(wave);
    if (idx < 0) {
        printf("Wave %d not found.\n", wave);
        return;
    }
    entries.erase(entries.begin() + idx);
    printf("Removed wave %d.\n", wave);
}

void WaveEditor::cmdGenerate(int count) {
    entries.clear();
    global.totalWaves = count;
    loadDefaults();
    printf("Generated %d waves.\n", count);
}

// === JSON Parsing ===

const char* WaveEditor::skipWhitespace(const char* p) {
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    return p;
}

const char* WaveEditor::parseString(const char* p, std::string& out) {
    out.clear();
    if (*p != '"') return p;
    p++;
    while (*p && *p != '"') {
        if (*p == '\\') {
            p++;
            switch (*p) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                default: out += *p; break;
            }
        } else {
            out += *p;
        }
        p++;
    }
    if (*p == '"') p++;
    return p;
}

const char* WaveEditor::parseNumber(const char* p, float& out) {
    char* end;
    out = strtof(p, &end);
    return end;
}

const char* WaveEditor::parseInt(const char* p, int& out) {
    char* end;
    out = (int)strtol(p, &end, 10);
    return end;
}

std::string WaveEditor::escapeString(const char* s) {
    std::string out;
    for (const char* p = s; *p; p++) {
        switch (*p) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            default: out += *p; break;
        }
    }
    return out;
}

std::string WaveEditor::modifierFlagsToString(uint32_t flags) {
    if (flags == 0) return "NONE";
    std::string result;
    for (int i = 1; i < MODIFIER_COUNT; i++) {
        if (flags & MODIFIER_VALUES[i]) {
            if (!result.empty()) result += "|";
            result += MODIFIER_NAMES[i];
        }
    }
    return result;
}

uint32_t WaveEditor::stringToModifierFlags(const char* s) {
    if (!s || !*s) return 0;
    if (strcmp(s, "NONE") == 0) return 0;
    
    // Try hex (0x...)
    if (strncmp(s, "0x", 2) == 0 || strncmp(s, "0X", 2) == 0) {
        return (uint32_t)strtol(s, nullptr, 16);
    }
    
    uint32_t flags = 0;
    // Parse pipe-delimited list
    std::string input(s);
    size_t pos = 0;
    while (pos < input.size()) {
        size_t pipe = input.find('|', pos);
        std::string token = (pipe == std::string::npos) ? input.substr(pos) : input.substr(pos, pipe - pos);
        
        for (int i = 0; i < MODIFIER_COUNT; i++) {
            if (token == MODIFIER_NAMES[i]) {
                flags |= MODIFIER_VALUES[i];
                break;
            }
        }
        
        if (pipe == std::string::npos) break;
        pos = pipe + 1;
    }
    return flags;
}

// === JSON Load ===

bool WaveEditor::load(const char* filename) {
    return parseJSON(filename);
}

bool WaveEditor::parseJSON(const char* filename) {
    FILE* f = fopen(filename, "r");
    if (!f) {
        printf("Cannot open file: %s\n", filename);
        return false;
    }
    
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    
    char* buffer = (char*)malloc(size + 1);
    if (!buffer) {
        fclose(f);
        return false;
    }
    
    size_t read = fread(buffer, 1, size, f);
    buffer[read] = '\0';
    fclose(f);
    
    const char* p = skipWhitespace(buffer);
    
    if (*p != '{') {
        printf("Expected '{' at start of JSON\n");
        free(buffer);
        return false;
    }
    p++;
    
    entries.clear();
    
    while (*p) {
        p = skipWhitespace(p);
        if (*p == '}') break;
        
        if (*p == ',') {
            p++;
            continue;
        }
        
        // Parse key
        std::string key;
        p = parseString(p, key);
        p = skipWhitespace(p);
        
        if (*p != ':') {
            printf("Expected ':' after key\n");
            free(buffer);
            return false;
        }
        p++;
        p = skipWhitespace(p);
        
        if (key == "global") {
            // Parse global config object
            if (*p != '{') { printf("Expected '{' for global\n"); free(buffer); return false; }
            p++;
            while (*p) {
                p = skipWhitespace(p);
                if (*p == '}') break;
                if (*p == ',') { p++; continue; }
                
                std::string gkey;
                p = parseString(p, gkey);
                p = skipWhitespace(p);
                if (*p != ':') { free(buffer); return false; }
                p++;
                p = skipWhitespace(p);
                
                float val;
                if (gkey == "maxBots") { p = parseInt(p, global.maxBots); }
                else if (gkey == "bossEvery") { p = parseInt(p, global.bossEvery); }
                else if (gkey == "difficultyCurve") { p = parseNumber(p, val); global.difficultyCurve = val; }
                else if (gkey == "speedPenalty") { p = parseNumber(p, val); global.speedPenalty = val; }
                else if (gkey == "totalWaves") { p = parseInt(p, global.totalWaves); }
                else {
                    // Skip unknown
                    while (*p && *p != ',' && *p != '}') p++;
                }
            }
            if (*p == '}') p++;
        }
        else if (key == "waves") {
            // Parse array of wave entries
            if (*p != '[') { printf("Expected '[' for waves\n"); free(buffer); return false; }
            p++;
            while (*p) {
                p = skipWhitespace(p);
                if (*p == ']') break;
                if (*p == ',') { p++; continue; }
                
                if (*p != '{') { printf("Expected '{' for wave entry\n"); free(buffer); return false; }
                p++;
                
                WaveConfigEntry e;
                
                while (*p) {
                    p = skipWhitespace(p);
                    if (*p == '}') break;
                    if (*p == ',') { p++; continue; }
                    
                    std::string wkey;
                    p = parseString(p, wkey);
                    p = skipWhitespace(p);
                    if (*p != ':') { free(buffer); return false; }
                    p++;
                    p = skipWhitespace(p);
                    
                    float val;
                    if (wkey == "wave") { p = parseInt(p, e.wave); }
                    else if (wkey == "botCount") { p = parseInt(p, e.botCount); }
                    else if (wkey == "healthMultiplier") { p = parseNumber(p, val); e.healthMultiplier = val; }
                    else if (wkey == "speedMultiplier") { p = parseNumber(p, val); e.speedMultiplier = val; }
                    else if (wkey == "isBoss") { 
                        if (*p == 't') { e.isBoss = true; p += 4; }
                        else { e.isBoss = false; p += 5; }
                    }
                    else if (wkey == "bossCount") { p = parseInt(p, e.bossCount); }
                    else if (wkey == "minionCount") { p = parseInt(p, e.minionCount); }
                    else if (wkey == "modifiers") {
                        std::string modStr;
                        p = parseString(p, modStr);
                        e.modifiers = stringToModifierFlags(modStr.c_str());
                    }
                    else if (wkey == "overridden") {
                        if (*p == 't') { e.overridden = true; p += 4; }
                        else { e.overridden = false; p += 5; }
                    }
                    else {
                        // Skip unknown value
                        while (*p && *p != ',' && *p != '}') p++;
                    }
                }
                
                clampEntry(e);
                entries.push_back(e);
                
                if (*p == '}') p++;
            }
            if (*p == ']') p++;
        }
        else {
            // Skip unknown key
            while (*p && *p != ',' && *p != '}') p++;
        }
    }
    
    free(buffer);
    
    // Sort entries by wave number
    std::sort(entries.begin(), entries.end(), [](const WaveConfigEntry& a, const WaveConfigEntry& b) {
        return a.wave < b.wave;
    });
    
    printf("Loaded %d waves from %s\n", (int)entries.size(), filename);
    return true;
}

// === JSON Save ===

bool WaveEditor::save(const char* filename) {
    return writeJSON(filename);
}

bool WaveEditor::writeJSON(const char* filename) {
    FILE* f = fopen(filename, "w");
    if (!f) {
        printf("Cannot create file: %s\n", filename);
        return false;
    }
    
    fprintf(f, "{\n");
    
    // Global config
    fprintf(f, "  \"global\": {\n");
    fprintf(f, "    \"maxBots\": %d,\n", global.maxBots);
    fprintf(f, "    \"bossEvery\": %d,\n", global.bossEvery);
    fprintf(f, "    \"difficultyCurve\": %.2f,\n", global.difficultyCurve);
    fprintf(f, "    \"speedPenalty\": %.2f,\n", global.speedPenalty);
    fprintf(f, "    \"totalWaves\": %d\n", global.totalWaves);
    fprintf(f, "  },\n");
    
    // Waves array
    fprintf(f, "  \"waves\": [\n");
    
    for (int i = 0; i < (int)entries.size(); i++) {
        auto& e = entries[i];
        fprintf(f, "    {\n");
        fprintf(f, "      \"wave\": %d,\n", e.wave);
        fprintf(f, "      \"botCount\": %d,\n", e.botCount);
        fprintf(f, "      \"healthMultiplier\": %.2f,\n", e.healthMultiplier);
        fprintf(f, "      \"speedMultiplier\": %.2f,\n", e.speedMultiplier);
        fprintf(f, "      \"isBoss\": %s,\n", e.isBoss ? "true" : "false");
        fprintf(f, "      \"bossCount\": %d,\n", e.bossCount);
        fprintf(f, "      \"minionCount\": %d,\n", e.minionCount);
        fprintf(f, "      \"modifiers\": \"%s\",\n", modifierFlagsToString(e.modifiers).c_str());
        fprintf(f, "      \"overridden\": %s\n", e.overridden ? "true" : "false");
        fprintf(f, "    }%s\n", (i < (int)entries.size() - 1) ? "," : "");
    }
    
    fprintf(f, "  ]\n");
    fprintf(f, "}\n");
    
    fclose(f);
    printf("Saved %d waves to %s\n", (int)entries.size(), filename);
    return true;
}
