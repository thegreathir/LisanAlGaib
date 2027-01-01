#include <catch2/catch_test_macros.hpp>

#include "lisan_al_gaib/agent/formation_set.hpp"
#include "lisan_al_gaib/agent/helios_coach.hpp"
#include "lisan_al_gaib/agent/helios_player.hpp"
#include "lisan_al_gaib/agent/kick_table_data.hpp"
#include "lisan_al_gaib/protocol/trace_v1.hpp"
#include "support/diff_reporter.hpp"
#include "support/snapshot_loader.hpp"

#include <array>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

using namespace lisan_al_gaib::agent;
using namespace lisan_al_gaib::protocol;
using namespace lisan_al_gaib::test_support;

namespace {

// Reconstructs exact Trace v1 CMD envelopes matching harness/protocol_decoder.py
struct PlayerCmdEnvelopeTracker {
    AgentId aid;
    CmdStream stream;
    std::uint64_t next_index = 0;
    std::int32_t cur_cycle = kPreInitCycle;
    std::uint32_t cur_stopped = 0;
    std::uint32_t primary_count = 0;
    std::map<std::tuple<std::int32_t, std::uint32_t, Phase>, std::uint16_t> phase_ordinals;

    explicit PlayerCmdEnvelopeTracker(AgentId id) : aid(id) {
        stream.header = TraceHeader{
            kTraceSchemaVersion, id.side, id.uniform, Direction::Cmd, id.role, 0
        };
    }

    void observe(const ObsEvent& obs) {
        cur_cycle = obs.cycle;
        cur_stopped = obs.stopped_count;
        if (std::holds_alternative<ObsSeeGlobal>(obs.payload)
            || std::holds_alternative<ObsSenseBody>(obs.payload)) {
            ++primary_count;
        }
    }

    void emit(const CmdPayload& payload) {
        Phase phase = Phase::DecisionCmd;
        if (std::holds_alternative<CmdInit>(payload)) {
            phase = Phase::PreInit;
        } else if (std::holds_alternative<CmdBye>(payload)) {
            phase = Phase::Disconnect;
        } else if (std::holds_alternative<CmdEye>(payload)
                   || std::holds_alternative<CmdEar>(payload)
                   || std::holds_alternative<CmdSynchSee>(payload)
                   || std::holds_alternative<CmdClang>(payload)
                   || std::holds_alternative<CmdCompression>(payload)) {
            phase = (cur_cycle <= 0 && primary_count == 0) ? Phase::ParamSetup : Phase::Control;
        } else {
            phase = Phase::DecisionCmd;
        }

        const auto key = std::make_tuple(cur_cycle, cur_stopped, phase);
        const std::uint16_t ord = phase_ordinals[key]++;

        CmdEvent ev;
        ev.stream_index = next_index++;
        ev.cycle = cur_cycle;
        ev.stopped_count = cur_stopped;
        ev.phase = phase;
        ev.message_ordinal = ord;
        ev.payload = payload;
        stream.events.push_back(std::move(ev));
    }
};

PlayerActorConfig make_e1_player_config(const std::string& team_name, bool goalie) {
    PlayerActorConfig cfg;
    cfg.team_name = team_name;
    cfg.version = 18.0;
    cfg.goalie = goalie;
    cfg.synch_see = true;
    cfg.use_communication = true;
    cfg.hear_opponent_audio = false;
    cfg.audio_shift = 0;
    cfg.normal_view_time_thr = 20;
    cfg.compression = -1;
    return cfg;
}

CoachActorConfig make_e1_coach_config(const std::string& team_name) {
    CoachActorConfig cfg;
    cfg.team_name = team_name;
    cfg.version = 18.0;
    cfg.use_coach_name = false;
    cfg.use_eye = true;
    cfg.hear_say = true;
    cfg.use_hetero = true;
    cfg.use_advise = true;
    cfg.use_freeform = true;
    cfg.use_team_graphic = false;
    cfg.analyze_player_type = true;
    cfg.audio_shift = 0;
    cfg.compression = -1;
    return cfg;
}

std::shared_ptr<const FormationSet> load_shared_formations() {
    return FormationSet::load_from_dir(FormationSet::default_formations_dir());
}

std::shared_ptr<const KickTableData> build_shared_kick_table(const ObsStream& sample_obs) {
    AgentServerParams sp;
    AgentPlayerParams pp;
    bool got_sp = false;
    bool got_pp = false;
    for (const auto& ev : sample_obs.events) {
        if (const auto* s = std::get_if<ObsServerParam>(&ev.payload)) {
            sp.apply(*s);
            got_sp = true;
        } else if (const auto* p = std::get_if<ObsPlayerParam>(&ev.payload)) {
            pp.apply(*p);
            got_pp = true;
        }
        if (got_sp && got_pp) break;
    }
    REQUIRE(got_sp);
    REQUIRE(got_pp);
    return KickTableData::create(sp, pp);
}

void verify_all_24_agents_interleaved(
    std::array<HeliosPlayer, 22>& players,
    HeliosCoach& lc,
    HeliosCoach& rc,
    const SnapshotLoader& loader,
    std::int64_t seed
) {
    const auto snap = loader.load_seed(seed, SnapshotComponent::Obs | SnapshotComponent::Cmd);
    const std::string seed_label = "seed_" + std::to_string(seed);

    std::array<AgentId, 22> player_ids{};
    std::array<std::string, 22> player_names{};
    std::array<ObsStream, 22> player_obs{};
    std::vector<PlayerCmdEnvelopeTracker> player_out;
    player_out.reserve(22);

    for (std::size_t i = 0; i < 22; ++i) {
        const bool is_left = (i < 11);
        const std::uint8_t unum = static_cast<std::uint8_t>((i % 11) + 1);
        player_ids[i] = AgentId{is_left ? Side::Left : Side::Right, unum, AgentRole::Player};
        char buf[8];
        std::snprintf(buf, sizeof(buf), "%c%02u", is_left ? 'L' : 'R', static_cast<unsigned>(unum));
        player_names[i] = buf;
        player_obs[i] = decode_obs_stream(snap.obs_raw.at(player_names[i]), player_ids[i]);
        player_out.emplace_back(player_ids[i]);
    }

    const auto kick_table_data = build_shared_kick_table(player_obs[0]);

    for (std::size_t i = 0; i < 22; ++i) {
        const bool is_left = (i < 11);
        const bool goalie = ((i % 11) == 0);
        players[i].set_kick_table_data(kick_table_data);
        players[i].reset(make_e1_player_config(is_left ? "HELIOS_L" : "HELIOS_R", goalie));
        player_out[i].emit(players[i].initial_command());
    }

    const AgentId lc_id{Side::Left, 0, AgentRole::OnlineCoach};
    const AgentId rc_id{Side::Right, 0, AgentRole::OnlineCoach};
    const auto lc_obs = decode_obs_stream(snap.obs_raw.at("LC"), lc_id);
    const auto rc_obs = decode_obs_stream(snap.obs_raw.at("RC"), rc_id);
    PlayerCmdEnvelopeTracker lc_out(lc_id);
    PlayerCmdEnvelopeTracker rc_out(rc_id);

    lc.reset(make_e1_coach_config("HELIOS_L"));
    rc.reset(make_e1_coach_config("HELIOS_R"));
    lc_out.emit(lc.initial_command());
    rc_out.emit(rc.initial_command());

    auto step_actor = [](auto& actor, PlayerCmdEnvelopeTracker& out, const ObsEvent& obs) {
        out.observe(obs);
        std::vector<CmdPayload> immediate;
        actor.on_observation(obs, immediate);
        for (const auto& c : immediate) {
            out.emit(c);
        }
        if (std::holds_alternative<ObsThink>(obs.payload)) {
            std::vector<CmdPayload> decision;
            actor.decide(decision);
            for (const auto& c : decision) {
                out.emit(c);
            }
        }
    };

    std::size_t max_len = std::max(lc_obs.events.size(), rc_obs.events.size());
    for (std::size_t i = 0; i < 22; ++i) {
        max_len = std::max(max_len, player_obs[i].events.size());
    }

    // Interleave all 24 actors round-by-round on 1 single thread to stress-test zero shared mutable state
    for (std::size_t step = 0; step < max_len; ++step) {
        for (std::size_t i = 0; i < 22; ++i) {
            if (step < player_obs[i].events.size()) {
                step_actor(players[i], player_out[i], player_obs[i].events[step]);
            }
        }
        if (step < lc_obs.events.size()) step_actor(lc, lc_out, lc_obs.events[step]);
        if (step < rc_obs.events.size()) step_actor(rc, rc_out, rc_obs.events[step]);
    }

    for (std::size_t i = 0; i < 22; ++i) {
        const auto encoded = encode_cmd_stream(player_out[i].stream);
        const auto diff = diff_cmd_streams(
            seed_label + "/" + player_names[i],
            snap.cmd_raw.at(player_names[i]),
            encoded
        );
        INFO(diff.value_or("OK"));
        REQUIRE_FALSE(diff.has_value());
    }
    {
        const auto encoded = encode_cmd_stream(lc_out.stream);
        const auto diff = diff_cmd_streams(seed_label + "/LC", snap.cmd_raw.at("LC"), encoded);
        INFO(diff.value_or("OK"));
        REQUIRE_FALSE(diff.has_value());
    }
    {
        const auto encoded = encode_cmd_stream(rc_out.stream);
        const auto diff = diff_cmd_streams(seed_label + "/RC", snap.cmd_raw.at("RC"), encoded);
        INFO(diff.value_or("OK"));
        REQUIRE_FALSE(diff.has_value());
    }
}

std::array<HeliosPlayer, 22> make_22_players(const std::shared_ptr<const FormationSet>& formations) {
    return std::array<HeliosPlayer, 22>{
        HeliosPlayer(formations), HeliosPlayer(formations), HeliosPlayer(formations), HeliosPlayer(formations),
        HeliosPlayer(formations), HeliosPlayer(formations), HeliosPlayer(formations), HeliosPlayer(formations),
        HeliosPlayer(formations), HeliosPlayer(formations), HeliosPlayer(formations), HeliosPlayer(formations),
        HeliosPlayer(formations), HeliosPlayer(formations), HeliosPlayer(formations), HeliosPlayer(formations),
        HeliosPlayer(formations), HeliosPlayer(formations), HeliosPlayer(formations), HeliosPlayer(formations),
        HeliosPlayer(formations), HeliosPlayer(formations)
    };
}

} // namespace

TEST_CASE("Open-loop 22 HeliosPlayers + 2 HeliosCoaches match frozen seed_0 byte-for-byte (interleaved)", "[agent][player][snapshot]") {
    SnapshotLoader loader;
    const auto formations = load_shared_formations();
    auto players = make_22_players(formations);
    HeliosCoach lc;
    HeliosCoach rc;
    verify_all_24_agents_interleaved(players, lc, rc, loader, 0);
}

TEST_CASE("HeliosPlayer single-thread isolation: multi-seed reset and RNG independence", "[agent][player][isolation]") {
    SnapshotLoader loader;
    const auto formations = load_shared_formations();
    auto players = make_22_players(formations);
    HeliosCoach lc;
    HeliosCoach rc;

    // 1. Multi-seed reset on identical reused instances: seed_0 -> seed_42 -> seed_0
    verify_all_24_agents_interleaved(players, lc, rc, loader, 0);
    verify_all_24_agents_interleaved(players, lc, rc, loader, 42);
    verify_all_24_agents_interleaved(players, lc, rc, loader, 0);

    // 2. Explicit LocalizationDefault RNG perturbation: advance L09 on seed_42 interleaved with L02 on seed_0
    const auto snap0 = loader.load_seed(0, SnapshotComponent::Obs | SnapshotComponent::Cmd);
    const auto snap42 = loader.load_seed(42, SnapshotComponent::Obs | SnapshotComponent::Cmd);
    const AgentId l02_id{Side::Left, 2, AgentRole::Player};
    const AgentId l09_id{Side::Left, 9, AgentRole::Player};
    const auto l02_obs = decode_obs_stream(snap0.obs_raw.at("L02"), l02_id);
    const auto l09_obs = decode_obs_stream(snap42.obs_raw.at("L09"), l09_id);
    const auto kt = build_shared_kick_table(l02_obs);

    HeliosPlayer p_clean(formations, kt);
    HeliosPlayer p_perturber(formations, kt);
    p_clean.reset(make_e1_player_config("HELIOS_L", false));
    p_perturber.reset(make_e1_player_config("HELIOS_L", false));

    PlayerCmdEnvelopeTracker clean_out(l02_id);
    clean_out.emit(p_clean.initial_command());

    std::size_t n = std::max(l02_obs.events.size(), l09_obs.events.size());
    for (std::size_t i = 0; i < n; ++i) {
        if (i < l09_obs.events.size()) {
            std::vector<CmdPayload> tmp;
            p_perturber.on_observation(l09_obs.events[i], tmp);
            if (std::holds_alternative<ObsThink>(l09_obs.events[i].payload)) {
                tmp.clear();
                p_perturber.decide(tmp);
            }
        }
        if (i < l02_obs.events.size()) {
            clean_out.observe(l02_obs.events[i]);
            std::vector<CmdPayload> imm;
            p_clean.on_observation(l02_obs.events[i], imm);
            for (const auto& c : imm) clean_out.emit(c);
            if (std::holds_alternative<ObsThink>(l02_obs.events[i].payload)) {
                std::vector<CmdPayload> dec;
                p_clean.decide(dec);
                for (const auto& c : dec) clean_out.emit(c);
            }
        }
    }

    const auto diff = diff_cmd_streams(
        "seed_0/L02_perturbed_by_seed_42_L09",
        snap0.cmd_raw.at("L02"),
        encode_cmd_stream(clean_out.stream)
    );
    INFO(diff.value_or("OK"));
    REQUIRE_FALSE(diff.has_value());
}

TEST_CASE("Open-loop 24 agents match all 10 frozen seeds byte-for-byte (interleaved)", "[agent][player][snapshot-all]") {
    SnapshotLoader loader;
    const auto formations = load_shared_formations();
    auto players = make_22_players(formations);
    HeliosCoach lc;
    HeliosCoach rc;
    for (const auto& entry : loader.index().seeds) {
        DYNAMIC_SECTION("seed_" << entry.seed) {
            verify_all_24_agents_interleaved(players, lc, rc, loader, entry.seed);
        }
    }
}

TEST_CASE("Localization resampling preserves L02's first kickoff turn on every architecture", "[agent][player][rng]") {
    const auto snap = SnapshotLoader().load_seed(0, SnapshotComponent::Obs | SnapshotComponent::Cmd);
    const AgentId id{Side::Left, 2, AgentRole::Player};
    const auto obs = decode_obs_stream(snap.obs_raw.at("L02"), id);
    const auto expected = decode_cmd_stream(snap.cmd_raw.at("L02"), id);
    HeliosPlayer player(load_shared_formations(), build_shared_kick_table(obs));
    player.reset(make_e1_player_config("HELIOS_L", false));
    PlayerCmdEnvelopeTracker out(id);
    out.emit(player.initial_command());

    // The original ARM64 divergence occurred before the first running cycle.
    for (const auto& event : obs.events) {
        if (event.cycle > 0) break;
        out.observe(event);
        std::vector<CmdPayload> commands;
        player.on_observation(event, commands);
        for (const auto& cmd : commands) out.emit(cmd);
        if (std::holds_alternative<ObsThink>(event.payload)) {
            commands.clear();
            player.decide(commands);
            for (const auto& cmd : commands) out.emit(cmd);
        }
    }
    constexpr std::size_t kickoff_turn = 304;
    REQUIRE(out.stream.events.size() > kickoff_turn);
    const auto& turn = out.stream.events[kickoff_turn];
    REQUIRE(turn.cycle == 0);
    REQUIRE(turn.stopped_count == 99);
    REQUIRE(std::get<CmdTurn>(turn.payload).moment == std::get<CmdTurn>(expected.events.at(kickoff_turn).payload).moment);
}
