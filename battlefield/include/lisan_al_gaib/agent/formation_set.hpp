#pragma once

#include <rcsc/formation/formation.h>

#include <filesystem>
#include <memory>
#include <string>

namespace lisan_al_gaib::agent {

// Proven-immutable read-only bundle of the 13 HELIOS Base formations-dt/*.conf files.
// Safe to share via std::shared_ptr<const FormationSet> across all players and matches.
class FormationSet {
public:
    static constexpr const char* kBeforeKickOffConf = "before-kick-off.conf";
    static constexpr const char* kNormalFormationConf = "normal-formation.conf";
    static constexpr const char* kDefenseFormationConf = "defense-formation.conf";
    static constexpr const char* kOffenseFormationConf = "offense-formation.conf";
    static constexpr const char* kGoalKickOppFormationConf = "goal-kick-opp.conf";
    static constexpr const char* kGoalKickOurFormationConf = "goal-kick-our.conf";
    static constexpr const char* kGoalieCatchOppFormationConf = "goalie-catch-opp.conf";
    static constexpr const char* kGoalieCatchOurFormationConf = "goalie-catch-our.conf";
    static constexpr const char* kKickinOurFormationConf = "kickin-our-formation.conf";
    static constexpr const char* kSetplayOppFormationConf = "setplay-opp-formation.conf";
    static constexpr const char* kSetplayOurFormationConf = "setplay-our-formation.conf";
    static constexpr const char* kIndirectFreekickOppFormationConf = "indirect-freekick-opp-formation.conf";
    static constexpr const char* kIndirectFreekickOurFormationConf = "indirect-freekick-our-formation.conf";

    // Loads and validates all 13 formation files from formation_dir.
    // Rejects any directory containing a forbidden "kick-table" file.
    [[nodiscard]] static std::shared_ptr<const FormationSet> load_from_dir(
        const std::filesystem::path& formation_dir
    );

    [[nodiscard]] static std::filesystem::path default_formations_dir();

    [[nodiscard]] int goalie_unum() const noexcept { return goalie_unum_; }
    [[nodiscard]] const rcsc::Formation::ConstPtr& before_kick_off() const noexcept { return before_kick_off_; }
    [[nodiscard]] const rcsc::Formation::ConstPtr& normal() const noexcept { return normal_; }
    [[nodiscard]] const rcsc::Formation::ConstPtr& defense() const noexcept { return defense_; }
    [[nodiscard]] const rcsc::Formation::ConstPtr& offense() const noexcept { return offense_; }
    [[nodiscard]] const rcsc::Formation::ConstPtr& goal_kick_opp() const noexcept { return goal_kick_opp_; }
    [[nodiscard]] const rcsc::Formation::ConstPtr& goal_kick_our() const noexcept { return goal_kick_our_; }
    [[nodiscard]] const rcsc::Formation::ConstPtr& goalie_catch_opp() const noexcept { return goalie_catch_opp_; }
    [[nodiscard]] const rcsc::Formation::ConstPtr& goalie_catch_our() const noexcept { return goalie_catch_our_; }
    [[nodiscard]] const rcsc::Formation::ConstPtr& kickin_our() const noexcept { return kickin_our_; }
    [[nodiscard]] const rcsc::Formation::ConstPtr& setplay_opp() const noexcept { return setplay_opp_; }
    [[nodiscard]] const rcsc::Formation::ConstPtr& setplay_our() const noexcept { return setplay_our_; }
    [[nodiscard]] const rcsc::Formation::ConstPtr& indirect_freekick_opp() const noexcept { return indirect_freekick_opp_; }
    [[nodiscard]] const rcsc::Formation::ConstPtr& indirect_freekick_our() const noexcept { return indirect_freekick_our_; }

private:
    int goalie_unum_ = -1;
    rcsc::Formation::ConstPtr before_kick_off_;
    rcsc::Formation::ConstPtr normal_;
    rcsc::Formation::ConstPtr defense_;
    rcsc::Formation::ConstPtr offense_;
    rcsc::Formation::ConstPtr goal_kick_opp_;
    rcsc::Formation::ConstPtr goal_kick_our_;
    rcsc::Formation::ConstPtr goalie_catch_opp_;
    rcsc::Formation::ConstPtr goalie_catch_our_;
    rcsc::Formation::ConstPtr kickin_our_;
    rcsc::Formation::ConstPtr setplay_opp_;
    rcsc::Formation::ConstPtr setplay_our_;
    rcsc::Formation::ConstPtr indirect_freekick_opp_;
    rcsc::Formation::ConstPtr indirect_freekick_our_;
};

} // namespace lisan_al_gaib::agent
