#include <catch2/catch_test_macros.hpp>

#include "lisan_al_gaib/protocol/trace_v1.hpp"
#include "lisan_al_gaib/protocol/validator.hpp"

using namespace lisan_al_gaib::protocol;

namespace {

ObsStream make_minimal_player_obs() {
    ObsStream s;
    s.header = TraceHeader{kTraceSchemaVersion, Side::Left, 1, Direction::Obs, AgentRole::Player, 0};
    ObsEvent ev;
    ev.stream_index = 0;
    ev.cycle = 0;
    ev.stopped_count = 0;
    ev.phase = Phase::Think;
    ev.message_ordinal = 0;
    ev.payload = ObsThink{};
    s.events.push_back(std::move(ev));
    return s;
}

CmdStream make_minimal_coach_cmd() {
    CmdStream s;
    s.header = TraceHeader{kTraceSchemaVersion, Side::Left, 0, Direction::Cmd, AgentRole::OnlineCoach, 0};
    CmdEvent ev;
    ev.stream_index = 0;
    ev.cycle = 0;
    ev.stopped_count = 0;
    ev.phase = Phase::DecisionCmd;
    ev.message_ordinal = 0;
    ev.payload = CmdDone{};
    s.events.push_back(std::move(ev));
    return s;
}

} // namespace

TEST_CASE("Trace v1 rejects malformed headers and truncated/trailing streams fail-closed", "[protocol]") {
    const auto valid_obs = encode_obs_stream(make_minimal_player_obs());
    REQUIRE_NOTHROW(decode_obs_stream(valid_obs));

    SECTION("Empty buffer rejected") {
        std::vector<std::byte> empty;
        REQUIRE_THROWS_AS(decode_obs_stream(empty), TraceFormatError);
    }

    SECTION("Header-only buffer rejected") {
        const auto hdr = encode_trace_header(make_minimal_player_obs().header);
        REQUIRE_THROWS_AS(decode_obs_stream(hdr), TraceFormatError);
    }

    SECTION("Corrupted magic rejected") {
        auto bad = valid_obs;
        bad[0] = std::byte{'X'};
        REQUIRE_THROWS_AS(decode_obs_stream(bad), TraceFormatError);
    }

    SECTION("Unsupported schema version rejected") {
        auto bad = valid_obs;
        bad[9] = std::byte{2};
        REQUIRE_THROWS_AS(decode_obs_stream(bad), TraceFormatError);
    }

    SECTION("Truncated record body rejected") {
        auto bad = valid_obs;
        bad.pop_back();
        REQUIRE_THROWS_AS(decode_obs_stream(bad), TraceFormatError);
    }

    SECTION("Trailing unparsed bytes inside record payload rejected") {
        auto bad = valid_obs;
        // Increment body_len by 1 and append 1 extra byte
        bad[19] = static_cast<std::byte>(std::to_integer<std::uint8_t>(bad[19]) + 1);
        bad.push_back(std::byte{0x42});
        REQUIRE_THROWS_AS(decode_obs_stream(bad), TraceFormatError);
    }

    SECTION("Non-monotonic stream_index rejected") {
        auto bad = valid_obs;
        bad[27] = std::byte{1}; // stream_index = 1 instead of 0
        REQUIRE_THROWS_AS(decode_obs_stream(bad), TraceFormatError);
    }

    SECTION("Invalid player uniform (0) or coach uniform (1) rejected") {
        TraceHeader bad_player{kTraceSchemaVersion, Side::Left, 0, Direction::Obs, AgentRole::Player, 0};
        REQUIRE_THROWS_AS(validate_header(bad_player), TraceFormatError);
        TraceHeader bad_coach{kTraceSchemaVersion, Side::Left, 1, Direction::Obs, AgentRole::OnlineCoach, 0};
        REQUIRE_THROWS_AS(validate_header(bad_coach), TraceFormatError);
    }
}

TEST_CASE("Trace v1 enforces strict competition role separation fail-closed", "[protocol]") {
    SECTION("Player cannot receive OBS_SEE_GLOBAL or OBS_COACH_INIT") {
        ObsEvent sg;
        sg.payload = ObsSeeGlobal{};
        REQUIRE_THROWS_AS(validate_obs_event(AgentRole::Player, sg), TraceFormatError);

        ObsEvent ci;
        ci.payload = ObsCoachInit{Side::Left};
        REQUIRE_THROWS_AS(validate_obs_event(AgentRole::Player, ci), TraceFormatError);
    }

    SECTION("Online coach cannot receive OBS_SEE or OBS_SENSE_BODY") {
        ObsEvent see;
        see.payload = ObsSee{};
        REQUIRE_THROWS_AS(validate_obs_event(AgentRole::OnlineCoach, see), TraceFormatError);

        ObsEvent sb;
        sb.payload = ObsSenseBody{};
        REQUIRE_THROWS_AS(validate_obs_event(AgentRole::OnlineCoach, sb), TraceFormatError);
    }

    SECTION("Player cannot submit coach commands; coach cannot submit player movement") {
        CmdEvent eye;
        eye.payload = CmdEye{1};
        REQUIRE_THROWS_AS(validate_cmd_event(AgentRole::Player, eye), TraceFormatError);

        CmdEvent dash;
        dash.payload = CmdDash{100.0, std::nullopt};
        REQUIRE_THROWS_AS(validate_cmd_event(AgentRole::OnlineCoach, dash), TraceFormatError);
    }

    SECTION("Direction mismatch in decode fails closed") {
        const auto coach_cmd = encode_cmd_stream(make_minimal_coach_cmd());
        REQUIRE_THROWS_AS(decode_obs_stream(coach_cmd), TraceFormatError);
    }
}

TEST_CASE("Incremental trace records reject unknown roles before writing", "[protocol][append]") {
    const auto unknown = static_cast<AgentRole>(2);
    const std::vector<std::byte> prefix{std::byte{0xab}};
    auto out = prefix;
    SECTION("Coach observation") {
        ObsEvent obs;
        obs.payload = ObsSeeGlobal{};
        CHECK_THROWS_AS(append_record(out, unknown, 0, obs), TraceFormatError);
        CHECK(out == prefix);
        REQUIRE_NOTHROW(append_record(out, AgentRole::OnlineCoach, 0, obs));
    }
    SECTION("Coach command") {
        CmdEvent cmd;
        cmd.payload = CmdEye{1};
        CHECK_THROWS_AS(append_record(out, unknown, 0, cmd), TraceFormatError);
        CHECK(out == prefix);
        REQUIRE_NOTHROW(append_record(out, AgentRole::OnlineCoach, 0, cmd));
    }
}
