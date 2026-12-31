#include "lisan_al_gaib/ulg6/ulg6_writer.hpp"

#include "lisan_al_gaib/sim/config.hpp"
#include "lisan_al_gaib/sim/geom.hpp"

#include <iomanip>

namespace lisan_al_gaib::ulg6 {

namespace {

constexpr double kPosPrec = 0.0001;
constexpr double kDegPrec = 0.001;

void write_param_entry(std::ostringstream& os, const protocol::ParamEntry& e) {
    os << '(' << e.key << ' ';
    switch (e.tag) {
        case protocol::ParamTag::Int64:
            os << std::get<std::int64_t>(e.value);
            break;
        case protocol::ParamTag::F64:
            os << std::get<double>(e.value);
            break;
        case protocol::ParamTag::Bool:
            os << (std::get<bool>(e.value) ? 1 : 0);
            break;
        case protocol::ParamTag::Str:
            os << '"' << std::get<std::string>(e.value) << '"';
            break;
    }
    os << ')';
}

} // namespace

void Ulg6Writer::reset() {
    out_.str("");
    out_.clear();
    open_ = false;
    wrote_final_cycle_ = false;
    last_pm_ = sim::PlayMode::Null;
    last_team_l_.clear();
    last_team_r_.clear();
    last_score_l_ = 0;
    last_score_r_ = 0;
    last_pen_l_ = 0;
    last_pen_r_ = 0;
}

void Ulg6Writer::attach(sim::SimCallbacks& callbacks) {
    callbacks.on_game_log_open = [this](const sim::MatchEngine& eng) { on_open(eng); };
    callbacks.on_game_log_step = [this](const sim::MatchEngine& eng) { on_step(eng); };
    callbacks.on_game_log_msg = [this](const sim::MatchEngine& eng, int t, int b, const std::string& m) {
        on_msg(eng, t, b, m);
    };
    callbacks.on_game_log_close = [this](const sim::MatchEngine& eng) { on_close(eng); };
}

void Ulg6Writer::on_open(const sim::MatchEngine& engine) {
    reset();
    open_ = true;

    // 1. ULG6 header
    out_ << "ULG6\n";

    // 2. (server_param ...) at version 999 (all v1..v19 + 999 params, excluding v1000 E1 options)
    {
        const auto sp = engine.server_params().to_obs_server_param(999);
        out_ << "(server_param ";
        for (const auto& entry : sp.entries) {
            write_param_entry(out_, entry);
        }
        out_ << ")\n";
    }

    // 3. (player_param ...) at version 999
    {
        const auto pp = engine.player_params().to_obs_player_param(999);
        out_ << "(player_param ";
        for (const auto& entry : pp.entries) {
            write_param_entry(out_, entry);
        }
        out_ << ")\n";
    }

    // 4. 18 x (player_type ...) at version 999
    for (const auto& pt : engine.player_types()) {
        const auto obs_pt = pt.to_obs_player_type(999);
        out_ << "(player_type ";
        for (const auto& entry : obs_pt.entries) {
            write_param_entry(out_, entry);
        }
        out_ << ")\n";
    }
}

void Ulg6Writer::on_step(const sim::MatchEngine& engine) {
    if (!open_) return;
    const sim::PlayMode pm = engine.playmode();
    if (pm != sim::PlayMode::BeforeKickOff && pm != sim::PlayMode::TimeOver) {
        write_step_impl(engine);
    } else if (pm == sim::PlayMode::TimeOver && !wrote_final_cycle_) {
        write_step_impl(engine);
        wrote_final_cycle_ = true;
    }
}

void Ulg6Writer::write_step_impl(const sim::MatchEngine& engine) {
    if (last_pm_ != engine.playmode()) {
        last_pm_ = engine.playmode();
        write_playmode(engine);
    }

    const auto& tl = engine.team_left();
    const auto& tr = engine.team_right();
    if (last_score_l_ != tl.point || last_score_r_ != tr.point ||
        last_pen_l_ != tl.pen_taken || last_pen_r_ != tr.pen_taken ||
        last_team_l_ != tl.name || last_team_r_ != tr.name) {
        last_team_l_ = tl.name;
        last_team_r_ = tr.name;
        last_score_l_ = tl.point;
        last_score_r_ = tr.point;
        last_pen_l_ = tl.pen_taken;
        last_pen_r_ = tr.pen_taken;
        write_team(engine);
    }

    write_show(engine);
}

void Ulg6Writer::write_playmode(const sim::MatchEngine& engine) {
    out_ << "(playmode " << engine.time() << ' '
         << sim::playmode_to_string(engine.playmode()) << ")\n";
}

void Ulg6Writer::write_team(const sim::MatchEngine& engine) {
    const auto& tl = engine.team_left();
    const auto& tr = engine.team_right();
    out_ << "(team " << engine.time() << ' '
         << (tl.name.empty() ? "null" : tl.name) << ' '
         << (tr.name.empty() ? "null" : tr.name) << ' '
         << tl.point << ' ' << tr.point;
    if (tl.pen_taken > 0 || tr.pen_taken > 0) {
        out_ << ' ' << tl.pen_point << ' ' << (tl.pen_taken - tl.pen_point)
             << ' ' << tr.pen_point << ' ' << (tr.pen_taken - tr.pen_point);
    }
    out_ << ")\n";
}

void Ulg6Writer::write_show(const sim::MatchEngine& engine) {
    const auto& b = engine.ball();
    out_ << "(show " << engine.time()
         << " ((b) "
         << sim::quantize(b.pos.x, kPosPrec) << ' '
         << sim::quantize(b.pos.y, kPosPrec) << ' '
         << sim::quantize(b.vel.x, kPosPrec) << ' '
         << sim::quantize(b.vel.y, kPosPrec) << ')';

    for (const auto& p : engine.players()) {
        out_ << " ((" << (p.side == sim::SimSide::Left ? 'l' : 'r') << ' ' << p.unum << ") "
             << p.player_type_id << ' '
             << std::hex << std::showbase << p.state << std::dec << std::noshowbase << ' '
             << sim::quantize(p.pos.x, kPosPrec) << ' '
             << sim::quantize(p.pos.y, kPosPrec) << ' '
             << sim::quantize(p.vel.x, kPosPrec) << ' '
             << sim::quantize(p.vel.y, kPosPrec) << ' '
             << sim::quantize(sim::rad2deg(p.angle_body_committed), kDegPrec) << ' '
             << sim::quantize(sim::rad2deg(p.angle_neck_committed), kDegPrec);

        if (p.arm.is_pointing()) {
            out_ << ' ' << sim::quantize(p.arm.dest.x, kPosPrec)
                 << ' ' << sim::quantize(p.arm.dest.y, kPosPrec);
        }

        out_ << " (v " << (p.high_quality ? "h " : "l ")
             << sim::quantize(sim::rad2deg(p.visible_angle), kDegPrec) << ')';

        // ULG6 includes (fp focus_dist focus_dir_deg)
        out_ << " (fp " << sim::quantize(p.focus_dist, kPosPrec) << ' '
             << sim::quantize(sim::rad2deg(p.focus_dir), kPosPrec) << ')';

        // (s stamina effort recovery stamina_capacity)
        out_ << " (s " << p.stamina << ' ' << p.effort << ' ' << p.recovery << ' '
             << p.stamina_capacity << ')';

        if (p.enabled && p.focus_target_idx >= 0) {
            const auto& ft = engine.players()[static_cast<std::size_t>(p.focus_target_idx)];
            out_ << " (f " << (ft.side == sim::SimSide::Left ? 'l' : 'r') << ' ' << ft.unum << ')';
        }

        // (c kick dash turn catch move turn_neck change_view say tackle pointto attentionto change_focus)
        out_ << " (c "
             << p.kick_count << ' '
             << p.dash_count << ' '
             << p.turn_count << ' '
             << p.catch_count << ' '
             << p.move_count << ' '
             << p.turn_neck_count << ' '
             << p.change_view_count << ' '
             << p.say_count << ' '
             << p.tackle_count << ' '
             << p.arm.count << ' '
             << p.attentionto_count << ' '
             << p.change_focus_count << "))";
    }

    out_ << ")\n";
}

void Ulg6Writer::on_msg(const sim::MatchEngine& /*engine*/, int time, int board, const std::string& msg) {
    if (!open_) return;
    out_ << "(msg " << time << ' ' << board << " \"" << msg << "\")\n";
}

void Ulg6Writer::on_close(const sim::MatchEngine& engine) {
    if (!open_) return;
    // Matches InitSenderLoggerV4::sendTail() -> sendTeam()
    write_team(engine);
    open_ = false;
}

} // namespace lisan_al_gaib::ulg6
