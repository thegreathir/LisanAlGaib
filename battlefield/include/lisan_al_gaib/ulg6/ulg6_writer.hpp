#pragma once

#include "lisan_al_gaib/sim/match_engine.hpp"

#include <sstream>
#include <string>

namespace lisan_al_gaib::ulg6 {

// Optional, instance-owned ULG6 game-log serializer (matches rcssserver ULG6 match.rcg byte-for-byte).
// Strictly decoupled from the runtime protocol (zero s-expression parsing; output-only).
class Ulg6Writer {
public:
    void reset();

    void on_open(const sim::MatchEngine& engine);
    void on_step(const sim::MatchEngine& engine);
    void on_msg(const sim::MatchEngine& engine, int time, int board, const std::string& msg);
    void on_close(const sim::MatchEngine& engine);

    [[nodiscard]] std::string str() const { return out_.str(); }

    // Convenience helper to attach this writer to SimCallbacks
    void attach(sim::SimCallbacks& callbacks);

private:
    void write_step_impl(const sim::MatchEngine& engine);
    void write_playmode(const sim::MatchEngine& engine);
    void write_team(const sim::MatchEngine& engine);
    void write_show(const sim::MatchEngine& engine);

    std::ostringstream out_;
    bool open_ = false;
    bool wrote_final_cycle_ = false;
    sim::PlayMode last_pm_ = sim::PlayMode::Null;
    std::string last_team_l_;
    std::string last_team_r_;
    int last_score_l_ = 0;
    int last_score_r_ = 0;
    int last_pen_l_ = 0;
    int last_pen_r_ = 0;
};

} // namespace lisan_al_gaib::ulg6
