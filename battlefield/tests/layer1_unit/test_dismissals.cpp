#include <catch2/catch_test_macros.hpp>

#include "lisan_al_gaib/runner/artifact_sink.hpp"
#include "lisan_al_gaib/sim/match_engine.hpp"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <vector>

namespace lisan_al_gaib::test {
namespace {

using namespace protocol;
using namespace sim;

struct CardMatch {
    MatchEngine engine;
    runner::ArtifactSink sink;

    void start(int seed, double red_probability = 0.0) {
        MatchConfig cfg;
        cfg.seed = seed;
        cfg.server.synch_mode = true;
        cfg.server.auto_mode = true;
        cfg.server.kick_off_wait = 1;
        cfg.server.game_over_wait = 1;
        cfg.server.half_time = 1;
        cfg.server.nr_extra_halfs = 0;
        cfg.server.penalty_shoot_outs = false;
        cfg.server.foul_detect_probability = 1.0;
        cfg.server.red_card_probability = red_probability;

        sink.reset();
        SimCallbacks cb;
        sink.ulg6_writer().attach(cb);
        cb.on_obs = [this](AgentId id, const ObsEvent& ev) { sink.on_obs(id, ev); };
        cb.on_commit_diag = [this](const CommitDiagRecord& rec) { sink.on_commit_diag(rec); };
        engine.reset(cfg, std::move(cb));
        for (const auto* team : {"Left", "Right"}) {
            for (int u = 1; u <= 11; ++u) {
                engine.register_player(CmdInit{team, 18.0, u == 1, std::nullopt});
            }
        }
        for (const auto* team : {"Left", "Right"}) {
            auto id = engine.register_online_coach(CmdInit{team, 18.0, false, std::nullopt});
            engine.apply_setup_command(id, CmdEvent{.phase = Phase::ParamSetup, .payload = CmdEye{1}});
        }
        engine.finalize_roster_and_start();
        REQUIRE(engine.advance_to_next_decision_round());
        engine.change_play_mode(PlayMode::PlayOn);
    }

    const std::vector<ObsEvent>& events(std::size_t slot) const {
        return sink.obs_stream(AgentId::from_canonical_index(slot)).events;
    }

    std::vector<std::string> cards(std::size_t slot) const {
        std::vector<std::string> messages;
        for (const auto& ev : events(slot)) {
            const auto* hear = std::get_if<ObsHear>(&ev.payload);
            if (hear && hear->sender_kind == HearSenderKind::Referee && hear->message &&
                hear->message->find("_card_") != std::string::npos) {
                messages.push_back(*hear->message);
            }
        }
        return messages;
    }

    void commit(std::size_t slot = 0, std::initializer_list<CmdPayload> actions = {}) {
        std::array<std::vector<CmdEvent>, kNumAgents> cmds;
        std::array<std::uint32_t, kNumAgents> dgrams{};
        for (const auto& action : actions) cmds[slot].push_back(CmdEvent{.payload = action});
        for (std::size_t i = 0; i < kNumAgents; ++i) {
            if (i < kNumPlayers && !engine.players()[i].enabled) continue;
            cmds[i].push_back(CmdEvent{.payload = CmdDone{}});
            dgrams[i] = 1;
        }
        engine.commit_decision_round(cmds, dgrams);
    }
};

// rcssserver 19.0.0 Stadium::yellowCard/redCard notify listeners before Player::discard.
TEST_CASE("A foul announces direct red or second yellow to the tackler before dismissal", "[sim][cards]") {
    CardMatch match;
    std::vector<std::string> expected;
    SECTION("direct red") {
        match.start(7, 1.0);
        expected = {"red_card_l_2"};
    }
    SECTION("second yellow") {
        match.start(7);
        match.engine.yellow_card(SimSide::Left, 2);
        REQUIRE(match.engine.players()[1].enabled);
        REQUIRE(match.engine.players()[1].card_count == 1);
        expected = {"yellow_card_l_2", "yellow_card_l_2", "red_card_l_2"};
    }

    auto& engine = match.engine;
    auto& tackler = engine.players()[1];
    auto& opponent = engine.players()[12];
    engine.move_ball({0, 0}, {});
    tackler.pos = {-1.0, 0};
    tackler.stamina = 500;
    opponent.pos = {-0.4, 0};
    opponent.dash_cycles = 1;
    opponent.angle_body_committed = tackler.angle_body_committed = 0;
    match.commit(1, {CmdTackle{0, true}, CmdSay{"late"}});
    REQUIRE(engine.playmode() == PlayMode::FoulChargeLeft);
    REQUIRE(tackler.foul_count == 1);
    REQUIRE(tackler.say_count == 0);
    REQUIRE_FALSE(tackler.enabled);
    REQUIRE_FALSE(tackler.connected);
    REQUIRE(tackler.card_count == 2);
    REQUIRE(tackler.state == player_state::kRedCard);
    for (std::size_t i = 0; i < kNumAgents; ++i) REQUIRE(match.cards(i) == expected);

    const auto last = match.events(1).size();
    const auto rng = engine.rng().engine();
    engine.red_card(SimSide::Left, 2);
    engine.yellow_card(SimSide::Left, 2);
    REQUIRE(engine.rng().engine() == rng);
    REQUIRE(engine.advance_to_next_decision_round());
    REQUIRE(tackler.stamina == 500);
    for (std::size_t coach = kNumPlayers; coach < kNumAgents; ++coach) {
        const auto& observations = match.events(coach);
        auto latest = std::find_if(observations.rbegin(), observations.rend(), [](const ObsEvent& ev) {
            return std::holds_alternative<ObsSeeGlobal>(ev.payload);
        });
        REQUIRE(latest != observations.rend());
        const auto& objects = std::get<ObsSeeGlobal>(latest->payload).objects;
        REQUIRE(std::ranges::count(objects, SeeGlobalObjClass::Player, &SeeGlobalObject::obj_class) == 21);
        REQUIRE(std::ranges::none_of(objects, [](const SeeGlobalObject& obj) {
            return obj.name == "Left" && obj.unum == 2;
        }));
    }
    match.commit(1, {CmdSay{"stale"}});
    REQUIRE(tackler.say_count == 0);
    REQUIRE(match.events(1).size() == last);
    REQUIRE(match.sink.commit_diag().back().dgrams.at("L02") == 0);

    // Player::substitute resets card bits. It cannot return a dismissed slot to play.
    REQUIRE(engine.advance_to_next_decision_round());
    match.commit(kNumPlayers, {CmdChangePlayerType{2, false, 1}});
    REQUIRE(tackler.player_type_id == 1);
    REQUIRE_FALSE(tackler.has_red_card());
    REQUIRE(engine.advance_to_next_decision_round());
    REQUIRE(match.events(1).size() == last);
    REQUIRE_THROWS_AS(engine.register_player(CmdInit{"Left", 18.0, false, std::nullopt}), std::runtime_error);
    while (engine.advance_to_next_decision_round()) {
        REQUIRE(engine.round_ordinal() < 200);
        match.commit();
    }
    REQUIRE(engine.playmode() == PlayMode::TimeOver);
    REQUIRE(match.events(1).size() == last);
}

TEST_CASE("A dismissed keeper releases the caught ball", "[sim][cards]") {
    CardMatch match;
    match.start(42);
    auto& engine = match.engine;
    engine.players()[0].pos = {-48, 0};
    engine.players()[0].angle_body_committed = 0;
    engine.move_ball({-47.5, 0}, {});
    match.commit(0, {CmdCatch{0}});
    REQUIRE(engine.ball_catcher_idx() == 0);
    engine.red_card(SimSide::Left, 1);
    REQUIRE(engine.ball_catcher_idx() == -1);
}

TEST_CASE("Multiple dismissals preserve slots, listener RNG and deterministic completion", "[sim][cards]") {
    auto begin = [](CardMatch& match, int seed) {
        match.start(seed);
        auto& engine = match.engine;
        engine.red_card(SimSide::Right, 11);
        engine.red_card(SimSide::Left, 4);
        engine.red_card(SimSide::Left, 8);
        match.commit();
        REQUIRE(engine.players()[21].unum == 11);
        REQUIRE(engine.players()[21].side == SimSide::Right);
        REQUIRE(engine.remote_player_order().size() == 19);
        for (int idx : {21, 3, 7}) {
            REQUIRE(std::ranges::count(engine.remote_player_order(), idx) == 0);
        }

        // Stadium::sendRefereeAudio shuffles the surviving players and both coaches.
        auto expected = engine.rng().engine();
        std::array<int, 21> listeners{};
        std::shuffle(listeners.begin(), listeners.end(), expected);
        engine.send_referee_audio("play_on");
        REQUIRE(engine.rng().engine() == expected);
    };
    auto step = [](CardMatch& match) {
        if (!match.engine.advance_to_next_decision_round()) return false;
        REQUIRE(match.engine.round_ordinal() < 100);
        match.commit();
        const auto& perm = match.sink.commit_diag().back().perm;
        REQUIRE(perm.size() == 19);
        for (auto id : {"R11", "L04", "L08"}) REQUIRE(std::ranges::count(perm, id) == 0);
        return true;
    };

    CardMatch reference, a, b;
    begin(reference, 7);
    while (step(reference)) {}
    REQUIRE(reference.engine.time() == 20);
    REQUIRE(reference.engine.playmode() == PlayMode::TimeOver);
    REQUIRE(reference.sink.match_rcg().find("(result ") != std::string::npos);
    begin(a, 7);
    begin(b, 42);
    while (a.engine.alive() || b.engine.alive()) {
        if (b.engine.alive()) step(b);
        if (a.engine.alive()) step(a);
    }
    REQUIRE(b.engine.time() == 20);
    REQUIRE(a.sink.commit_diag() == reference.sink.commit_diag());
    REQUIRE(a.sink.match_rcg() == reference.sink.match_rcg());
    for (auto id : canonical_roster()) {
        REQUIRE(encode_obs_stream(a.sink.obs_stream(id)) == encode_obs_stream(reference.sink.obs_stream(id)));
    }

    a.start(7);
    REQUIRE(a.engine.remote_player_order().size() == kNumPlayers);
    for (const auto& p : a.engine.players()) {
        REQUIRE(p.enabled);
        REQUIRE_FALSE(p.dismissed);
        REQUIRE(p.card_count == 0);
        REQUIRE(std::ranges::any_of(a.events(p.canonical_index), [](const ObsEvent& ev) {
            return std::holds_alternative<ObsThink>(ev.payload);
        }));
    }
}

TEST_CASE("An unexpected player disconnect still fails the round", "[sim][cards]") {
    CardMatch match;
    match.start(7);
    REQUIRE_THROWS_AS(match.commit(1, {CmdBye{}}), std::runtime_error);
}

} // namespace
} // namespace lisan_al_gaib::test
