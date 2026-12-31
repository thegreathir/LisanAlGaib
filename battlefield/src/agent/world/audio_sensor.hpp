#pragma once

#include "iso_common.hpp"
#include "iso_params.hpp"
#include "lisan_al_gaib/protocol/obs_events.hpp"

#include <list>
#include <string>
#include <unordered_map>

namespace lisan_al_gaib::agent::iso {

// Typed AudioSensor populated directly from protocol::ObsHear (ZERO s-expressions)
class AudioSensor {
public:
    using ParserMap = std::unordered_map<char, SayMessageParser::Ptr>;
    using FreeformParserMap = std::unordered_map<std::string, FreeformMessageParser::Ptr>;

    AudioSensor() = default;

    void reset() {
        M_teammate_message_time.assign(-1, 0);
        M_teammate_messages.clear();
        M_opponent_message_time.assign(-1, 0);
        M_opponent_messages.clear();
        M_freeform_message_time.assign(-1, 0);
        M_freeform_message.clear();
        M_trainer_message_time.assign(-1, 0);
        M_trainer_message.clear();
    }

    void addSayMessageParser(SayMessageParser::Ptr parser) {
        if (parser) M_say_message_parsers[parser->header()] = std::move(parser);
    }
    void addFreeformMessageParser(FreeformMessageParser::Ptr parser) {
        if (parser) M_freeform_parsers[parser->type()] = std::move(parser);
    }
    ParserMap& sayParsers() noexcept { return M_say_message_parsers; }

    void from_player_obs(const protocol::ObsHear& obs, const GameTime& current);
    void from_coach_obs(const protocol::ObsHear& obs, const GameTime& current);

    [[nodiscard]] const GameTime& teammateMessageTime() const noexcept { return M_teammate_message_time; }
    [[nodiscard]] const std::list<HearMessage>& teammateMessages() const noexcept { return M_teammate_messages; }
    [[nodiscard]] const GameTime& opponentMessageTime() const noexcept { return M_opponent_message_time; }
    [[nodiscard]] const std::list<HearMessage>& opponentMessages() const noexcept { return M_opponent_messages; }
    [[nodiscard]] const GameTime& freeformMessageTime() const noexcept { return M_freeform_message_time; }
    [[nodiscard]] const std::string& freeformMessage() const noexcept { return M_freeform_message; }
    [[nodiscard]] const GameTime& trainerMessageTime() const noexcept { return M_trainer_message_time; }
    [[nodiscard]] const std::string& trainerMessage() const noexcept { return M_trainer_message; }

private:
    void parseTeammateMessage(const HearMessage& message);
    bool parseFreeformMessage();

    ParserMap M_say_message_parsers;
    FreeformParserMap M_freeform_parsers;
    GameTime M_teammate_message_time{-1, 0};
    std::list<HearMessage> M_teammate_messages;
    GameTime M_opponent_message_time{-1, 0};
    std::list<HearMessage> M_opponent_messages;
    GameTime M_freeform_message_time{-1, 0};
    std::string M_freeform_message;
    GameTime M_trainer_message_time{-1, 0};
    std::string M_trainer_message;
};

} // namespace lisan_al_gaib::agent::iso
