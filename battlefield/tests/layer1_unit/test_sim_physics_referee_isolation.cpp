#include <catch2/catch_test_macros.hpp>

#include "lisan_al_gaib/sim/geom.hpp"
#include "lisan_al_gaib/sim/match_engine.hpp"
#include "lisan_al_gaib/sim/referee.hpp"

#include <cmath>
#include <stdexcept>

using namespace lisan_al_gaib::protocol;
using namespace lisan_al_gaib::sim;

TEST_CASE("Geometry helpers match rcssserver quantization, angles, and post intersection", "[unit][sim]") {
    REQUIRE(quantize(1.23456, 0.01) == 1.23);
    REQUIRE(quantize(1.235, 0.01) == 1.24); // round-to-even (std::rint)
    REQUIRE(quantize(1.225, 0.01) == 1.22); // round-to-even (std::rint)
    REQUIRE(quantize(42.0, 0.0) == 42.0);

    // normalize_angle keeps +pi as +pi (strict > kPi)
    REQUIRE(normalize_angle(kPi) == kPi);
    REQUIRE(normalize_angle(-kPi) == -kPi);
    REQUIRE(std::fabs(normalize_angle(3.0 * kPi) - kPi) < 1e-12);

    // Vec2::normalize matches PVector::normalize (*this *= l / max(r(), EPS))
    Vec2 v{3.0, 4.0};
    v.normalize(10.0);
    REQUIRE(std::fabs(v.x - 6.0) < 1e-12);
    REQUIRE(std::fabs(v.y - 8.0) < 1e-12);

    Vec2 zero{0.0, 0.0};
    zero.normalize(5.0);
    REQUIRE(zero.x == 0.0);
    REQUIRE(zero.y == 0.0);

    // Segment intersecting right-top goal post
    const CircleArea post = nearest_post(Vec2{52.2, 8.3}, 0.085, 14.02);
    Vec2 inter{};
    REQUIRE(intersect_segment_circle(Vec2{52.2, 8.3}, Vec2{52.5, 6.1}, post, inter));
    REQUIRE(std::fabs((inter - post.center).r() - post.radius) < 1e-9);
}

TEST_CASE("MatchConfig rejects non-competition server privileges fail-closed", "[unit][sim]") {
    MatchConfig cfg;
    REQUIRE_NOTHROW(cfg.validate_competition_legal());

    {
        MatchConfig bad = cfg;
        bad.server.fullstate_l = true;
        REQUIRE_THROWS_AS(bad.validate_competition_legal(), std::invalid_argument);
    }
    {
        MatchConfig bad = cfg;
        bad.server.fullstate_r = true;
        REQUIRE_THROWS_AS(bad.validate_competition_legal(), std::invalid_argument);
    }
    {
        MatchConfig bad = cfg;
        bad.server.coach = true;
        REQUIRE_THROWS_AS(bad.validate_competition_legal(), std::invalid_argument);
    }
    {
        MatchConfig bad = cfg;
        bad.server.coach_w_referee = true;
        REQUIRE_THROWS_AS(bad.validate_competition_legal(), std::invalid_argument);
    }
    {
        MatchConfig bad = cfg;
        bad.server.max_monitors = 1;
        REQUIRE_THROWS_AS(bad.validate_competition_legal(), std::invalid_argument);
    }
    {
        MatchConfig bad = cfg;
        bad.server.send_comms = true;
        REQUIRE_THROWS_AS(bad.validate_competition_legal(), std::invalid_argument);
    }
}

TEST_CASE("Two independent MatchEngine instances run interleaved with zero cross-contamination", "[unit][sim][isolation]") {
    auto setup_engine = [](MatchEngine& eng, std::int64_t seed, std::vector<CommitDiagRecord>& diag) {
        MatchConfig cfg;
        cfg.seed = seed;
        cfg.server.synch_mode = true;
        cfg.server.auto_mode = true;
        cfg.server.kick_off_wait = 5;
        SimCallbacks cb;
        cb.on_commit_diag = [&](const CommitDiagRecord& r) { diag.push_back(r); };
        eng.reset(cfg, std::move(cb));

        for (int u = 1; u <= 11; ++u) {
            eng.register_player(CmdInit{"L_TEAM", 18.0, u == 1, std::nullopt});
        }
        for (int u = 1; u <= 11; ++u) {
            eng.register_player(CmdInit{"R_TEAM", 18.0, u == 1, std::nullopt});
        }
        eng.register_online_coach(CmdInit{"L_TEAM", 18.0, false, std::nullopt});
        eng.register_online_coach(CmdInit{"R_TEAM", 18.0, false, std::nullopt});
        eng.finalize_roster_and_start();
    };

    std::vector<CommitDiagRecord> diag_a_ref, diag_a_interleaved, diag_b_interleaved;
    std::array<std::vector<CmdEvent>, kNumAgents> noop_cmds;
    std::array<std::uint32_t, kNumAgents> dgrams{};
    for (std::size_t i = 0; i < kNumAgents; ++i) {
        CmdEvent done;
        done.payload = CmdDone{};
        noop_cmds[i].push_back(done);
        dgrams[i] = 1;
    }

    // Reference standalone run for seed 7
    {
        MatchEngine eng;
        setup_engine(eng, 7, diag_a_ref);
        for (int r = 0; r < 20; ++r) {
            REQUIRE(eng.advance_to_next_decision_round());
            eng.commit_decision_round(noop_cmds, dgrams);
        }
    }

    // Interleaved run of seed 7 and seed 999 on the same thread
    {
        MatchEngine eng_a, eng_b;
        setup_engine(eng_a, 7, diag_a_interleaved);
        setup_engine(eng_b, 999, diag_b_interleaved);
        for (int r = 0; r < 20; ++r) {
            REQUIRE(eng_a.advance_to_next_decision_round());
            REQUIRE(eng_b.advance_to_next_decision_round());
            eng_b.commit_decision_round(noop_cmds, dgrams);
            eng_a.commit_decision_round(noop_cmds, dgrams);
        }
    }

    REQUIRE(diag_a_interleaved.size() == diag_a_ref.size());
    for (std::size_t i = 0; i < diag_a_ref.size(); ++i) {
        REQUIRE(diag_a_interleaved[i].rng_before == diag_a_ref[i].rng_before);
        REQUIRE(diag_a_interleaved[i].rng_after == diag_a_ref[i].rng_after);
        REQUIRE(diag_a_interleaved[i].perm == diag_a_ref[i].perm);
        REQUIRE(diag_a_interleaved[i].playmode == diag_a_ref[i].playmode);
    }
    REQUIRE(diag_b_interleaved[0].rng_before != diag_a_interleaved[0].rng_before);
}
