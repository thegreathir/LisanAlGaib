#pragma once

#include "lisan_al_gaib/protocol/obs_events.hpp"
#include "lisan_al_gaib/sim/entities.hpp"
#include "lisan_al_gaib/sim/rng.hpp"

#include <array>
#include <map>
#include <string>
#include <vector>

namespace lisan_al_gaib::sim {

class MatchEngine;

// Synthesizes wire-faithful v18 observations (ObsSenseBody, ObsSee, ObsSeeGlobal)
// with ZERO s-expression serialization/deserialization.
[[nodiscard]] protocol::ObsSenseBody build_sense_body(const MatchEngine& engine, const PlayerState& self);
[[nodiscard]] protocol::ObsSee build_visual_see(MatchEngine& engine, PlayerState& self);
[[nodiscard]] protocol::ObsSeeGlobal build_coach_see_global(const MatchEngine& engine, const OnlineCoachState& coach);

// Canonical (side, unum)-ordered audio router matching rcssserver AudioSenderPlayerv8
// with patch 0003-deterministic-pointer-order.
class AudioRouter {
public:
    void reset();

    void queue_player_audio(
        const MatchEngine& engine,
        int sender_idx,
        const std::string& msg
    );

    void queue_coach_audio(
        int listener_idx,
        SimSide coach_side,
        const std::string& msg
    );

    // Flushes queued audio at sense_body phase (rcss::Listener::newCycle)
    // in the exact shuffled M_listeners order
    void flush_listener_audio(MatchEngine& engine, int listener_idx);

private:
    // Maps canonical player index (0..21) to rcssserver PlayerKeyLess order:
    // RIGHT (-1) < LEFT (+1), then unum ascending (1..11)
    static int player_key(const PlayerState& p) noexcept {
        return (p.side == SimSide::Right ? 0 : 100) + p.unum;
    }

    struct PendingPlayerMsg {
        int sender_idx = 0;
        std::string msg;
    };
    struct PendingCoachMsg {
        SimSide coach_side = SimSide::Neutral;
        std::string msg;
    };

    std::array<std::vector<PendingCoachMsg>, protocol::kNumPlayers> coach_queues_;
    std::array<std::vector<std::string>, protocol::kNumPlayers> self_queues_;
    std::array<std::multimap<int, PendingPlayerMsg>, protocol::kNumPlayers> player_queues_;
};

} // namespace lisan_al_gaib::sim
