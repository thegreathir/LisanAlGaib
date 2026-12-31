#include "lisan_al_gaib/agent/helios_coach.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace lisan_al_gaib::agent {

namespace {

struct RealSpeedMaxCmp {
    bool operator()(const AgentPlayerType* lhs, const AgentPlayerType* rhs) const noexcept {
        if (std::fabs(lhs->real_speed_max - rhs->real_speed_max) < 0.005) {
            return lhs->cycles_to_reach_max_speed < rhs->cycles_to_reach_max_speed;
        }
        return lhs->real_speed_max > rhs->real_speed_max;
    }
};

} // namespace

void HeliosCoach::reset(const CoachActorConfig& config) {
    config_ = config;
    sp_ = AgentServerParams{};
    pp_ = AgentPlayerParams{};
    pts_.reset_default_type(sp_);
    audio_codec_.create_map(config_.audio_shift);
    world_.reset(sp_, pp_);

    server_alive_ = true;
    think_received_ = false;
    server_cycle_stopped_ = true;
    last_decision_time_.assign(-1, 0);
    current_time_.assign(0, 0);
    game_mode_ = AgentGameMode{};
    visual_ = CoachVisualData{};

    first_substituted_ = false;
    last_say_time_.assign(0, 0);
    opponent_player_types_.fill(kHeteroDefault);
    pending_freeform_messages_.clear();
}

protocol::CmdInit HeliosCoach::initial_command() const {
    protocol::CmdInit cmd;
    cmd.team_name = config_.team_name;
    cmd.version = config_.version;
    cmd.goalie = false;
    if (config_.use_coach_name && !config_.coach_name.empty()) {
        cmd.coach_name = config_.coach_name;
    }
    return cmd;
}

void HeliosCoach::on_observation(
    const protocol::ObsEvent& obs,
    std::vector<protocol::CmdPayload>& out_immediate_cmds
) {
    std::visit(
        [&](const auto& payload) {
            using T = std::decay_t<decltype(payload)>;
            if constexpr (std::is_same_v<T, protocol::ObsCoachInit>) {
                handle_coach_init(payload, out_immediate_cmds);
            } else if constexpr (std::is_same_v<T, protocol::ObsServerParam>) {
                sp_.apply(payload);
                pts_.reset_default_type(sp_);
                world_.set_server_param(sp_);
            } else if constexpr (std::is_same_v<T, protocol::ObsPlayerParam>) {
                pp_.apply(payload);
                world_.set_player_param(pp_);
            } else if constexpr (std::is_same_v<T, protocol::ObsPlayerType>) {
                AgentPlayerType pt;
                pt.apply(payload, sp_);
                pts_.insert(pt, pp_);
            } else if constexpr (std::is_same_v<T, protocol::ObsSeeGlobal>) {
                handle_see_global(payload);
            } else if constexpr (std::is_same_v<T, protocol::ObsHear>) {
                handle_hear(payload, out_immediate_cmds);
            } else if constexpr (std::is_same_v<T, protocol::ObsThink>) {
                think_received_ = true;
            } else if constexpr (std::is_same_v<T, protocol::ObsChangePlayerType>) {
                handle_change_player_type(payload);
            } else if constexpr (std::is_same_v<T, protocol::ObsOk>) {
                handle_ok(payload);
            }
        },
        obs.payload
    );
}

void HeliosCoach::decide(std::vector<protocol::CmdPayload>& out_cmds) {
    if (!think_received_) {
        return;
    }

    if (last_decision_time_ != current_time_) {
        world_.update_just_before_decision(current_time_, sp_);

        do_substitute(out_cmds);
        say_player_types();
        send_freeform_messages(out_cmds);

        last_decision_time_ = current_time_;
    }

    if (think_received_) {
        out_cmds.push_back(protocol::CmdDone{});
        think_received_ = false;
    }

    pending_freeform_messages_.clear();
}

void HeliosCoach::update_current_time(std::int64_t new_cycle, bool by_see_global) {
    if (server_cycle_stopped_) {
        if (new_cycle != current_time_.cycle) {
            current_time_.assign(new_cycle, 0);
        } else if (by_see_global) {
            current_time_.assign(current_time_.cycle, current_time_.stopped + 1);
        }
    } else {
        current_time_.assign(new_cycle, 0);
    }
}

void HeliosCoach::update_server_status() {
    if (server_cycle_stopped_) {
        server_cycle_stopped_ = false;
    }
    if (game_mode_.is_server_cycle_stopped_mode()) {
        server_cycle_stopped_ = true;
    }
}

void HeliosCoach::handle_coach_init(
    const protocol::ObsCoachInit& init,
    std::vector<protocol::CmdPayload>& out_cmds
) {
    world_.init(config_.team_name, to_side_id(init.side), static_cast<int>(config_.version));

    if (config_.use_eye) {
        out_cmds.push_back(protocol::CmdEye{1});
    }
    if (0 < config_.compression && config_.compression <= 9) {
        out_cmds.push_back(protocol::CmdCompression{config_.compression});
    }
}

void HeliosCoach::handle_see_global(const protocol::ObsSeeGlobal& obs) {
    update_current_time(obs.time, true);
    visual_.parse_from_obs(obs, current_time_, sp_, pts_);
    if (visual_.time == current_time_) {
        world_.update_after_see_global(visual_, current_time_, sp_, pp_, pts_);
    }
}

void HeliosCoach::handle_hear(
    const protocol::ObsHear& hear,
    std::vector<protocol::CmdPayload>& out_cmds
) {
    update_current_time(hear.time, false);

    if (hear.sender_kind == protocol::HearSenderKind::Referee) {
        if (!hear.message) return;
        const std::string& mode = *hear.message;
        if (!game_mode_.update(mode, current_time_)) {
            if (mode.starts_with("yellow_card")) {
                char side_ch = '?';
                int unum = kUnumUnknown;
                if (std::sscanf(mode.c_str(), "yellow_card_%c_%d", &side_ch, &unum) == 2) {
                    const SideId s = (side_ch == 'l') ? SideId::Left
                                   : (side_ch == 'r') ? SideId::Right
                                                      : SideId::Neutral;
                    world_.set_card(s, unum, CardType::Yellow);
                }
            } else if (mode.starts_with("red_card")) {
                char side_ch = '?';
                int unum = kUnumUnknown;
                if (std::sscanf(mode.c_str(), "red_card_%c_%d", &side_ch, &unum) == 2) {
                    const SideId s = (side_ch == 'l') ? SideId::Left
                                   : (side_ch == 'r') ? SideId::Right
                                                      : SideId::Neutral;
                    world_.set_card(s, unum, CardType::Red);
                }
            }
            return;
        }

        update_server_status();
        if (game_mode_.is_game_end_mode()) {
            out_cmds.push_back(protocol::CmdBye{});
            server_alive_ = false;
            return;
        }
        world_.update_game_mode(game_mode_, current_time_);
    } else if (hear.sender_kind == protocol::HearSenderKind::CoachPlayerAudio) {
        if (!config_.hear_say || !hear.sender_name || !hear.message || hear.message->empty()) {
            return;
        }
        // sender_name format from rcssserver/Trace v1: "(p \"<teamname>\" <unum>[ goalie])"
        char ptag[8] = {};
        char team_buf[64] = {};
        int unum = 0;
        if (std::sscanf(hear.sender_name->c_str(), " ( %7s \"%63[^\"]\" %d", ptag, team_buf, &unum) == 3
            && ptag[0] == 'p'
            && 1 <= unum && unum <= 11
            && config_.team_name == team_buf) {
            world_.audio_memory.parse_teammate_say(
                unum,
                *hear.message,
                current_time_,
                audio_codec_
            );
        }
    }
}

void HeliosCoach::handle_change_player_type(const protocol::ObsChangePlayerType& cpt) {
    if (cpt.player_type.has_value()) {
        world_.change_player_type(world_.our_side, static_cast<int>(cpt.unum), *cpt.player_type, pp_);
    } else {
        world_.change_player_type(opposite_side(world_.our_side), static_cast<int>(cpt.unum), kHeteroUnknown, pp_);
    }
}

void HeliosCoach::handle_ok(const protocol::ObsOk& ok) {
    if (ok.subcommand == "team_names") {
        for (const auto& arg : ok.args) {
            char side_ch = '?';
            char name[32] = {};
            if (std::sscanf(arg.c_str(), "(team %c %31[^)])", &side_ch, name) == 2) {
                if (side_ch == 'l') world_.set_team_name(SideId::Left, name);
                else if (side_ch == 'r') world_.set_team_name(SideId::Right, name);
            }
        }
    }
}

void HeliosCoach::do_substitute(std::vector<protocol::CmdPayload>& out_cmds) {
    if (!first_substituted_ && world_.time.cycle == 0 && world_.time.stopped > 10) {
        do_first_substitute(out_cmds);
        first_substituted_ = true;
        return;
    }

    if (world_.time.cycle > 0
        && world_.game_mode.type() != AgentGameMode::Type::PlayOn
        && !world_.game_mode.is_penalty_kick_mode()) {
        do_substitute_tired_players(out_cmds);
        return;
    }
}

void HeliosCoach::do_first_substitute(std::vector<protocol::CmdPayload>& out_cmds) {
    std::vector<const AgentPlayerType*> candidates;
    for (int id = 0; id < pp_.player_types; ++id) {
        const AgentPlayerType* param = pts_.get(id);
        if (!param) continue;

        if (id == kHeteroDefault && pp_.allow_mult_default_type) {
            for (int i = 0; i <= kMaxPlayer; ++i) {
                candidates.push_back(param);
            }
        }
        for (int i = 0; i < pp_.pt_max; ++i) {
            candidates.push_back(param);
        }
    }

    static constexpr std::array<int, 10> kOrderedUnum = {11, 2, 3, 10, 9, 6, 4, 5, 7, 8};

    if (config_.version >= 14.0) {
        substitute_to(1, kHeteroDefault, out_cmds);
    }
    {
        auto it = candidates.begin();
        for (; it != candidates.end(); ++it) {
            if ((*it)->id == kHeteroDefault) {
                break;
            }
        }
        if (it != candidates.end()) {
            candidates.erase(it);
        }
    }

    for (int unum : kOrderedUnum) {
        if (!world_.current_state || !world_.current_state->teammate(unum)) {
            continue;
        }
        const int type = get_fastest_type(candidates);
        if (type != kHeteroUnknown) {
            substitute_to(unum, type, out_cmds);
        }
    }
}

void HeliosCoach::do_substitute_tired_players(std::vector<protocol::CmdPayload>& out_cmds) {
    int substitute_count = world_.our_substitute_count;
    if (substitute_count >= pp_.subs_max) {
        return;
    }

    const int half_time = sp_.actual_half_time();
    const int normal_time = half_time * sp_.nr_normal_halfs;
    if (world_.time.cycle < normal_time - 500) {
        return;
    }

    if (!world_.current_state) return;

    std::vector<int> tired_teammate_unum;
    for (const CoachPlayerObject* t : world_.current_state->teammates) {
        if (t && t->stamina.recovery < sp_.recover_init - 0.002) {
            tired_teammate_unum.push_back(t->unum);
        }
    }
    if (tired_teammate_unum.empty()) {
        return;
    }

    std::vector<const AgentPlayerType*> candidates;
    for (int id : world_.available_player_type_id) {
        const AgentPlayerType* param = pts_.get(id);
        if (param) {
            candidates.push_back(param);
        }
    }

    for (int unum : tired_teammate_unum) {
        const int type = get_fastest_type(candidates);
        if (type != kHeteroUnknown) {
            substitute_to(unum, type, out_cmds);
            if (++substitute_count >= pp_.subs_max) {
                break;
            }
        }
    }
}

void HeliosCoach::substitute_to(int unum, int type, std::vector<protocol::CmdPayload>& out_cmds) {
    if (world_.time.cycle > 0 && world_.our_substitute_count >= pp_.subs_max) {
        return;
    }
    const auto it = std::find(
        world_.available_player_type_id.begin(),
        world_.available_player_type_id.end(),
        type
    );
    if (it == world_.available_player_type_id.end()) {
        return;
    }
    if (unum < 1 || 11 < unum || type < kHeteroDefault || pp_.player_types <= type) {
        return;
    }
    out_cmds.push_back(protocol::CmdChangePlayerType{
        static_cast<std::uint8_t>(unum),
        false,
        type
    });
}

int HeliosCoach::get_fastest_type(std::vector<const AgentPlayerType*>& candidates) const {
    if (candidates.empty()) {
        return kHeteroUnknown;
    }

    std::sort(candidates.begin(), candidates.end(), RealSpeedMaxCmp{});

    auto best_type = candidates.end();
    double max_speed = 0.0;
    int min_cycle = 100;

    for (auto it = candidates.begin(); it != candidates.end(); ++it) {
        if ((*it)->real_speed_max < max_speed - 0.01) {
            break;
        }
        if ((*it)->cycles_to_reach_max_speed < min_cycle) {
            best_type = it;
            max_speed = (*best_type)->real_speed_max;
            min_cycle = (*best_type)->cycles_to_reach_max_speed;
            continue;
        }
        if ((*it)->cycles_to_reach_max_speed == min_cycle) {
            if ((*it)->get_one_step_stamina_consumption(sp_)
                < (*best_type)->get_one_step_stamina_consumption(sp_)) {
                best_type = it;
                max_speed = (*best_type)->real_speed_max;
            }
        }
    }

    if (best_type != candidates.end()) {
        const int id = (*best_type)->id;
        candidates.erase(best_type);
        return id;
    }
    return kHeteroUnknown;
}

void HeliosCoach::say_player_types() {
    if (!config_.use_freeform) return;
    if (!world_.can_send_freeform(sp_)) return;

    int analyzed_count = 0;
    for (int unum = 1; unum <= 11; ++unum) {
        const int id = world_.their_player_type_id[static_cast<std::size_t>(unum - 1)];
        if (id != opponent_player_types_[static_cast<std::size_t>(unum - 1)]) {
            opponent_player_types_[static_cast<std::size_t>(unum - 1)] = id;
            if (id != kHeteroUnknown) {
                ++analyzed_count;
            }
        }
    }

    if (analyzed_count == 0) {
        return;
    }

    std::string body;
    body.reserve(11);
    for (int i = 0; i < 11; ++i) {
        int id = opponent_player_types_[static_cast<std::size_t>(i)];
        if (id < kHeteroUnknown || pp_.player_types <= id) {
            id = kHeteroUnknown;
        }
        if (id == kHeteroUnknown) {
            body.push_back('-');
        } else {
            body.push_back(static_cast<char>('A' + id));
        }
    }

    pending_freeform_messages_.push_back("(pt " + body + ")");
    last_say_time_ = world_.time;
}

void HeliosCoach::send_freeform_messages(std::vector<protocol::CmdPayload>& out_cmds) {
    if (pending_freeform_messages_.empty()) return;
    if (!world_.can_send_freeform(sp_)) {
        pending_freeform_messages_.clear();
        return;
    }

    std::string msg;
    msg.reserve(static_cast<std::size_t>(sp_.say_coach_msg_size));
    for (const auto& part : pending_freeform_messages_) {
        if (static_cast<int>(msg.size() + part.size()) > sp_.say_coach_msg_size) {
            break;
        }
        msg += part;
    }
    if (msg.empty()) {
        pending_freeform_messages_.clear();
        return;
    }

    if (config_.version < 7.0) {
        out_cmds.push_back(protocol::CmdCoachSay{msg});
    } else {
        out_cmds.push_back(protocol::CmdCoachSay{"(freeform \"" + msg + "\")"});
    }
    world_.inc_freeform_send_count();
}

} // namespace lisan_al_gaib::agent
