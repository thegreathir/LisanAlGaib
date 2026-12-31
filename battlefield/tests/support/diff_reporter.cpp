#include "support/diff_reporter.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>

namespace lisan_al_gaib::test_support {

std::optional<std::string> diff_bytes(
    std::string_view label,
    std::span<const std::byte> expected,
    std::span<const std::byte> actual
) {
    const std::size_t common = std::min(expected.size(), actual.size());
    for (std::size_t i = 0; i < common; ++i) {
        if (expected[i] != actual[i]) {
            std::ostringstream oss;
            oss << label << ": first byte diff at offset " << i
                << " (expected 0x" << std::hex << std::setw(2) << std::setfill('0')
                << static_cast<unsigned>(std::to_integer<std::uint8_t>(expected[i]))
                << ", actual 0x" << std::setw(2)
                << static_cast<unsigned>(std::to_integer<std::uint8_t>(actual[i]))
                << std::dec << "; sizes expected=" << expected.size()
                << " actual=" << actual.size() << ")";
            return oss.str();
        }
    }
    if (expected.size() != actual.size()) {
        std::ostringstream oss;
        oss << label << ": byte length mismatch after " << common
            << " identical prefix bytes (expected=" << expected.size()
            << ", actual=" << actual.size() << ")";
        return oss.str();
    }
    return std::nullopt;
}

std::optional<std::string> diff_text_lines(
    std::string_view label,
    std::string_view expected,
    std::string_view actual
) {
    if (expected == actual) {
        return std::nullopt;
    }
    std::size_t line_no = 1;
    std::size_t pos_e = 0;
    std::size_t pos_a = 0;
    while (pos_e < expected.size() || pos_a < actual.size()) {
        const std::size_t nl_e = expected.find('\n', pos_e);
        const std::size_t nl_a = actual.find('\n', pos_a);
        const std::string_view le = (nl_e == std::string_view::npos)
            ? expected.substr(pos_e)
            : expected.substr(pos_e, nl_e - pos_e);
        const std::string_view la = (nl_a == std::string_view::npos)
            ? actual.substr(pos_a)
            : actual.substr(pos_a, nl_a - pos_a);
        if (le != la) {
            std::size_t col = 0;
            const std::size_t min_len = std::min(le.size(), la.size());
            while (col < min_len && le[col] == la[col]) ++col;
            const std::size_t start = (col > 40) ? (col - 40) : 0;
            std::ostringstream oss;
            oss << label << ": first line diff at line " << line_no << " col " << col << "\n"
                << "  expected (" << le.size() << " chars): " << le.substr(start, 180) << "\n"
                << "  actual   (" << la.size() << " chars): " << la.substr(start, 180);
            return oss.str();
        }
        pos_e = (nl_e == std::string_view::npos) ? expected.size() : (nl_e + 1);
        pos_a = (nl_a == std::string_view::npos) ? actual.size() : (nl_a + 1);
        ++line_no;
    }
    return std::string(label) + ": trailing newline mismatch";
}

namespace {

std::string summarize_see_diff(const protocol::ObsSee& e, const protocol::ObsSee& a) {
    std::ostringstream oss;
    oss << "see(time exp=" << e.time << " act=" << a.time
        << ", nobj exp=" << e.objects.size() << " act=" << a.objects.size() << ")";
    auto fmt = [](const protocol::SeeObject& o) {
        std::ostringstream s;
        s << "{cls=" << static_cast<int>(o.obj_class)
          << " fl=" << static_cast<int>(o.obj_flags);
        if (o.name) s << " name=\"" << *o.name << "\"";
        if (o.unum) s << " unum=" << static_cast<int>(*o.unum);
        if (o.dist) s << " dist=" << *o.dist;
        if (o.dir) s << " dir=" << *o.dir;
        if (o.vel_chg) s << " vel=(" << o.vel_chg->dist_chg << "," << o.vel_chg->dir_chg << ")";
        if (o.facing) s << " face=(" << o.facing->body_dir << "," << o.facing->head_dir << ")";
        if (o.point_dir) s << " pt=" << *o.point_dir;
        s << "}";
        return s.str();
    };
    const std::size_t n = std::min(e.objects.size(), a.objects.size());
    for (std::size_t j = 0; j < n; ++j) {
        const std::string fe = fmt(e.objects[j]);
        const std::string fa = fmt(a.objects[j]);
        if (fe != fa) {
            oss << "\n    first obj[" << j << "] diff:\n      exp=" << fe << "\n      act=" << fa;
            return oss.str();
        }
    }
    return oss.str();
}

std::string summarize_obs_diff(const protocol::ObsEvent& ee, const protocol::ObsEvent& ae) {
    if (ee.kind() != ae.kind()) {
        std::ostringstream oss;
        if (const auto* ah = std::get_if<protocol::ObsHear>(&ae.payload)) {
            oss << "\n  actual_hear(t=" << ah->time
                << " sk=" << static_cast<int>(ah->sender_kind)
                << " msg=\"" << ah->message.value_or("<none>") << "\")";
        }
        if (const auto* eh = std::get_if<protocol::ObsHear>(&ee.payload)) {
            oss << "\n  expected_hear(t=" << eh->time
                << " sk=" << static_cast<int>(eh->sender_kind)
                << " msg=\"" << eh->message.value_or("<none>") << "\")";
        }
        return oss.str();
    }
    if (const auto* es = std::get_if<protocol::ObsSee>(&ee.payload)) {
        return "\n  " + summarize_see_diff(*es, std::get<protocol::ObsSee>(ae.payload));
    }
    if (const auto* esb = std::get_if<protocol::ObsSenseBody>(&ee.payload)) {
        const auto& asb = std::get<protocol::ObsSenseBody>(ae.payload);
        std::ostringstream oss;
        oss << "\n  sense_body(t=" << esb->time << "/" << asb.time
            << " vw=" << static_cast<int>(esb->view_width) << "/" << static_cast<int>(asb.view_width)
            << " st=" << esb->stamina << "/" << asb.stamina
            << " spd=(" << esb->speed_mag << "," << esb->speed_dir << ")/(" << asb.speed_mag << "," << asb.speed_dir << ")"
            << " head=" << esb->head_angle << "/" << asb.head_angle
            << " cnts=(" << esb->kick_count << "," << esb->dash_count << "," << esb->turn_count
            << "," << esb->say_count << "," << esb->turn_neck_count << "," << esb->catch_count
            << "," << esb->move_count << "," << esb->change_view_count << ")/("
            << asb.kick_count << "," << asb.dash_count << "," << asb.turn_count
            << "," << asb.say_count << "," << asb.turn_neck_count << "," << asb.catch_count
            << "," << asb.move_count << "," << asb.change_view_count << "))";
        return oss.str();
    }
    if (const auto* eh = std::get_if<protocol::ObsHear>(&ee.payload)) {
        const auto& ah = std::get<protocol::ObsHear>(ae.payload);
        std::ostringstream oss;
        oss << "\n  hear(t=" << eh->time << "/" << ah.time
            << " sk=" << static_cast<int>(eh->sender_kind) << "/" << static_cast<int>(ah.sender_kind)
            << " msg=\"" << eh->message.value_or("<none>") << "\"/\"" << ah.message.value_or("<none>") << "\")";
        return oss.str();
    }
    return {};
}

} // namespace

std::optional<std::string> diff_obs_streams(
    std::string_view agent_id,
    std::span<const std::byte> expected,
    std::span<const std::byte> actual
) {
    const auto raw_diff = diff_bytes(std::string(agent_id) + ".obs", expected, actual);
    if (!raw_diff) {
        return std::nullopt;
    }
    try {
        const auto exp_s = protocol::decode_obs_stream(expected);
        const auto act_s = protocol::decode_obs_stream(actual);
        const std::size_t common = std::min(exp_s.events.size(), act_s.events.size());
        for (std::size_t i = 0; i < common; ++i) {
            const auto& es = exp_s.record_spans[i];
            const auto& as = act_s.record_spans[i];
            const auto eb = expected.subspan(es.offset, es.length);
            const auto ab = actual.subspan(as.offset, as.length);
            if (eb.size() != ab.size() || !std::equal(eb.begin(), eb.end(), ab.begin())) {
                const auto& ee = exp_s.events[i];
                const auto& ae = act_s.events[i];
                std::ostringstream oss;
                oss << agent_id << ".obs first diverging record #" << i
                    << " (exp cycle=" << ee.cycle << "/" << ee.stopped_count
                    << " phase=" << protocol::to_string(ee.phase)
                    << " ord=" << ee.message_ordinal
                    << " kind=" << protocol::to_string(ee.kind())
                    << ", act cycle=" << ae.cycle << "/" << ae.stopped_count
                    << " phase=" << protocol::to_string(ae.phase)
                    << " ord=" << ae.message_ordinal
                    << " kind=" << protocol::to_string(ae.kind()) << ")"
                    << summarize_obs_diff(ee, ae) << "\n  "
                    << *raw_diff;
                return oss.str();
            }
        }
        std::ostringstream oss;
        oss << agent_id << ".obs record count mismatch (expected=" << exp_s.events.size()
            << ", actual=" << act_s.events.size() << ")\n  " << *raw_diff;
        return oss.str();
    } catch (const std::exception& ex) {
        return *raw_diff + "\n  (decode error during diff: " + ex.what() + ")";
    }
}

std::string format_cmd_payload(const protocol::CmdPayload& p) {
    return std::visit([](const auto& c) -> std::string {
        using T = std::decay_t<decltype(c)>;
        std::ostringstream s;
        s << std::setprecision(17);
        if constexpr (std::is_same_v<T, protocol::CmdTurn>) {
            s << "turn(" << c.moment << ")";
        } else if constexpr (std::is_same_v<T, protocol::CmdDash>) {
            s << "dash(" << c.power;
            if (c.dir) s << "," << *c.dir;
            s << ")";
        } else if constexpr (std::is_same_v<T, protocol::CmdKick>) {
            s << "kick(" << c.power << "," << c.dir << ")";
        } else if constexpr (std::is_same_v<T, protocol::CmdMove>) {
            s << "move(" << c.x << "," << c.y << ")";
        } else if constexpr (std::is_same_v<T, protocol::CmdTackle>) {
            s << "tackle(" << c.power_or_dir << "," << (c.foul ? "true" : "false") << ")";
        } else if constexpr (std::is_same_v<T, protocol::CmdCatch>) {
            s << "catch(" << c.dir << ")";
        } else if constexpr (std::is_same_v<T, protocol::CmdTurnNeck>) {
            s << "turn_neck(" << c.moment << ")";
        } else if constexpr (std::is_same_v<T, protocol::CmdChangeView>) {
            s << "change_view(w=" << static_cast<int>(c.width) << ",q=" << (c.quality ? static_cast<int>(*c.quality) : -1) << ")";
        } else if constexpr (std::is_same_v<T, protocol::CmdChangeFocus>) {
            s << "change_focus(" << c.moment_dist << "," << c.moment_dir << ")";
        } else if constexpr (std::is_same_v<T, protocol::CmdSay>) {
            s << "say(\"" << c.message << "\")";
        } else if constexpr (std::is_same_v<T, protocol::CmdPointto>) {
            s << "pointto(mode=" << static_cast<int>(c.mode);
            if (c.target) s << "," << c.target->dist << "," << c.target->dir;
            s << ")";
        } else if constexpr (std::is_same_v<T, protocol::CmdAttentionto>) {
            s << "attentionto(mode=" << static_cast<int>(c.mode)
              << ",unum=" << (c.unum ? static_cast<int>(*c.unum) : -1) << ")";
        } else {
            s << "<other>";
        }
        return s.str();
    }, p);
}

std::optional<std::string> diff_cmd_streams(
    std::string_view agent_id,
    std::span<const std::byte> expected,
    std::span<const std::byte> actual
) {
    const auto raw_diff = diff_bytes(std::string(agent_id) + ".cmd", expected, actual);
    if (!raw_diff) {
        return std::nullopt;
    }
    try {
        const auto exp_s = protocol::decode_cmd_stream(expected);
        const auto act_s = protocol::decode_cmd_stream(actual);
        const std::size_t common = std::min(exp_s.events.size(), act_s.events.size());
        for (std::size_t i = 0; i < common; ++i) {
            const auto& es = exp_s.record_spans[i];
            const auto& as = act_s.record_spans[i];
            const auto eb = expected.subspan(es.offset, es.length);
            const auto ab = actual.subspan(as.offset, as.length);
            if (eb.size() != ab.size() || !std::equal(eb.begin(), eb.end(), ab.begin())) {
                const auto& ee = exp_s.events[i];
                const auto& ae = act_s.events[i];
                std::ostringstream oss;
                oss << agent_id << ".cmd first diverging record #" << i
                    << " (exp cycle=" << ee.cycle << "/" << ee.stopped_count
                    << " phase=" << protocol::to_string(ee.phase)
                    << " kind=" << protocol::to_string(ee.kind())
                    << " payload=" << format_cmd_payload(ee.payload)
                    << ", act cycle=" << ae.cycle << "/" << ae.stopped_count
                    << " phase=" << protocol::to_string(ae.phase)
                    << " kind=" << protocol::to_string(ae.kind())
                    << " payload=" << format_cmd_payload(ae.payload) << ")\n  "
                    << *raw_diff;
                return oss.str();
            }
        }
        std::ostringstream oss;
        oss << agent_id << ".cmd record count mismatch (expected=" << exp_s.events.size()
            << ", actual=" << act_s.events.size() << ")\n  " << *raw_diff;
        return oss.str();
    } catch (const std::exception& ex) {
        return *raw_diff + "\n  (decode error during diff: " + ex.what() + ")";
    }
}

std::optional<std::string> diff_commit_diag(
    const std::vector<protocol::CommitDiagRecord>& expected,
    const std::vector<protocol::CommitDiagRecord>& actual
) {
    const std::size_t common = std::min(expected.size(), actual.size());
    for (std::size_t i = 0; i < common; ++i) {
        const auto& e = expected[i];
        const auto& a = actual[i];
        if (e.round != a.round || e.cycle != a.cycle || e.stopped != a.stopped ||
            e.playmode != a.playmode || e.rng_before != a.rng_before ||
            e.rng_after != a.rng_after || e.perm != a.perm || e.dgrams != a.dgrams) {
            std::ostringstream oss;
            oss << "commit_diag first mismatch at round index " << i << ":\n"
                << "  expected: " << protocol::format_commit_diag_line(e) << "\n"
                << "  actual:   " << protocol::format_commit_diag_line(a);
            return oss.str();
        }
    }
    if (expected.size() != actual.size()) {
        std::ostringstream oss;
        oss << "commit_diag round count mismatch: expected=" << expected.size()
            << ", actual=" << actual.size();
        return oss.str();
    }
    return std::nullopt;
}

} // namespace lisan_al_gaib::test_support
