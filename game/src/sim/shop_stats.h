#pragma once
// One "ShopStats:" line per visit to the wave-clear shop, appended to
// neon-wave-stats.log next to the WaveStats lines: which overclocks were
// offered, what was bought, the points left and the time spent. Real
// runs showed no overclock purchases; this tells whether the offers or
// the shop are the problem.
//
// Pure bookkeeping (no SDL/GL): unit-tested in tests/test_wave_stats.
#include <cstdio>
#include <string>
#include <vector>

class ShopStats {
public:
    // The shop opened after `wave` with `points` to spend. offerA/offerB:
    // the overclock offers' names, "" for an empty slot.
    void open(int wave, const std::string& loadout, int points,
              const std::string& offerA, const std::string& offerB, double now) {
        *this = ShopStats();
        active_ = true;
        wave_ = wave;
        loadout_ = loadout;
        points_ = points;
        offers_[0] = token(offerA);
        offers_[1] = token(offerB);
        openedAt_ = now;
    }
    bool active() const { return active_; }

    // A purchase: a base upgrade ("weapon", "lightning", "health",
    // "speed") or an overclock (overclock = true, its name).
    void bought(const std::string& what, bool overclock = false) {
        if (!active_) return;
        bought_.push_back((overclock ? "oc:" : "") + token(what));
        if (overclock) overclocks_++;
    }
    int overclocksBought() const { return overclocks_; }

    // Closes the visit and returns its log line (no trailing newline);
    // "" when the shop was not open.
    std::string close(int pointsLeft, double now) {
        if (!active_) return "";
        active_ = false;
        std::string items;
        for (size_t i = 0; i < bought_.size(); i++) items += (i ? "," : "") + bought_[i];
        char buf[160];
        snprintf(buf, sizeof(buf), "ShopStats: wave=%d loadout=%s points=%d left=%d time=%.1f",
                 wave_, loadout_.c_str(), points_, pointsLeft, now - openedAt_);
        return std::string(buf) + " offers=" + offers_[0] + "|" + offers_[1] +
               " bought=" + (items.empty() ? "-" : items);
    }

private:
    // Names go into a space-separated line: spaces become '_', empty is '-'.
    static std::string token(const std::string& s) {
        if (s.empty()) return "-";
        std::string t = s;
        for (char& c : t) if (c == ' ') c = '_';
        return t;
    }
    bool active_ = false;
    int wave_ = 0, points_ = 0, overclocks_ = 0;
    std::string loadout_;
    std::string offers_[2];
    std::vector<std::string> bought_;
    double openedAt_ = 0.0;
};
