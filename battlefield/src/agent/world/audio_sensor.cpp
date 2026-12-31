#include "audio_sensor.hpp"

#include <cstdio>
#include <cstring>

namespace lisan_al_gaib::agent::iso {

void AudioSensor::from_player_obs(const protocol::ObsHear& obs, const GameTime& current) {
    if (!obs.message.has_value() || obs.message->empty()) {
        return;
    }

    if (obs.sender_kind == protocol::HearSenderKind::OurFull) {
        if (!obs.unum.has_value()) return;
        HearMessage msg;
        msg.unum_ = static_cast<int>(*obs.unum);
        msg.dir_ = obs.direction.value_or(0.0);
        msg.str_ = *obs.message;

        if (M_teammate_message_time != current) {
            M_teammate_message_time = current;
            M_teammate_messages.clear();
        }
        M_teammate_messages.push_back(msg);
        parseTeammateMessage(msg);
    } else if (obs.sender_kind == protocol::HearSenderKind::OppFull) {
        if (!obs.unum.has_value()) return;
        HearMessage msg;
        msg.unum_ = static_cast<int>(*obs.unum);
        msg.dir_ = obs.direction.value_or(0.0);
        msg.str_ = *obs.message;

        if (M_opponent_message_time != current) {
            M_opponent_message_time = current;
            M_opponent_messages.clear();
        }
        M_opponent_messages.push_back(msg);
    }
}

void AudioSensor::from_coach_obs(const protocol::ObsHear& obs, const GameTime& current) {
    if (!obs.message.has_value() || obs.message->empty()) {
        return;
    }

    std::string_view raw = *obs.message;
    // Strip optional "(freeform \"...\")" wrapper produced by Trace v1 / rcssserver
    if (raw.starts_with("(freeform ")) {
        const auto q1 = raw.find('"');
        const auto q2 = raw.rfind('"');
        if (q1 != std::string_view::npos && q2 != std::string_view::npos && q2 > q1) {
            M_freeform_message.assign(raw.substr(q1 + 1, q2 - q1 - 1));
        } else {
            return;
        }
    } else if (raw.size() >= 2 && raw.front() == '"' && raw.back() == '"') {
        M_freeform_message.assign(raw.substr(1, raw.size() - 2));
    } else {
        M_freeform_message.assign(raw);
    }

    if (parseFreeformMessage()) {
        M_freeform_message_time = current;
    }
}

void AudioSensor::parseTeammateMessage(const HearMessage& message) {
    if (message.str_.empty()) return;
    const char* msg = message.str_.c_str();
    while (*msg != '\0') {
        const auto it = M_say_message_parsers.find(*msg);
        if (it == M_say_message_parsers.end()) {
            return;
        }
        const int len = it->second->parse(message.unum_, message.dir_, msg, M_teammate_message_time);
        if (len <= 0) {
            return;
        }
        msg += len;
    }
}

bool AudioSensor::parseFreeformMessage() {
    if (M_freeform_message.empty()) return false;
    const char* msg = M_freeform_message.c_str();
    bool parsed_any = false;
    while (*msg != '\0') {
        while (*msg == ' ') ++msg;
        if (*msg == '\0') break;
        if (*msg != '(') return parsed_any;

        char type[32] = {};
        int n_read = 0;
        if (std::sscanf(msg, " ( %31[^ )] %n ", type, &n_read) != 1 || n_read == 0) {
            return parsed_any;
        }
        const auto it = M_freeform_parsers.find(type);
        if (it == M_freeform_parsers.end()) {
            return parsed_any;
        }
        const int len = it->second->parse(msg);
        if (len <= 0) {
            return parsed_any;
        }
        parsed_any = true;
        msg += len;
    }
    return parsed_any;
}

} // namespace lisan_al_gaib::agent::iso
