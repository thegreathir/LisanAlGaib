#include "lisan_al_gaib/agent/formation_set.hpp"

#include <rcsc/formation/formation_parser.h>

#include <stdexcept>

namespace lisan_al_gaib::agent {

std::filesystem::path FormationSet::default_formations_dir() {
#ifdef LISAN_AL_GAIB_HELIOS_DATADIR
    return std::filesystem::path(LISAN_AL_GAIB_HELIOS_DATADIR) / "formations-dt";
#else
    return std::filesystem::path("formations-dt");
#endif
}

std::shared_ptr<const FormationSet> FormationSet::load_from_dir(
    const std::filesystem::path& formation_dir
) {
    if (!std::filesystem::is_directory(formation_dir)) {
        throw std::runtime_error(
            "FormationSet: directory does not exist: " + formation_dir.string()
        );
    }

    // E1 invariant: kick-table must never be loaded from disk.
    if (std::filesystem::exists(formation_dir / "kick-table")) {
        throw std::runtime_error(
            "FormationSet: forbidden kick-table file found in " + formation_dir.string()
        );
    }

    auto set = std::make_shared<FormationSet>();

    auto load_one = [&](const char* filename) -> rcsc::Formation::ConstPtr {
        const auto path = formation_dir / filename;
        rcsc::Formation::Ptr f = rcsc::FormationParser::parse(path.string());
        if (!f) {
            throw std::runtime_error(
                "FormationSet: failed to parse formation file: " + path.string()
            );
        }
        for (int unum = 1; unum <= 11; ++unum) {
            const std::string role_name = f->roleName(unum);
            if (role_name == "Savior" || role_name == "Goalie") {
                if (set->goalie_unum_ < 0) {
                    set->goalie_unum_ = unum;
                } else if (set->goalie_unum_ != unum) {
                    throw std::runtime_error(
                        "FormationSet: inconsistent goalie unum in " + path.string()
                    );
                }
            }
        }
        return f;
    };

    set->before_kick_off_ = load_one(kBeforeKickOffConf);
    set->normal_ = load_one(kNormalFormationConf);
    set->defense_ = load_one(kDefenseFormationConf);
    set->offense_ = load_one(kOffenseFormationConf);
    set->goal_kick_opp_ = load_one(kGoalKickOppFormationConf);
    set->goal_kick_our_ = load_one(kGoalKickOurFormationConf);
    set->goalie_catch_opp_ = load_one(kGoalieCatchOppFormationConf);
    set->goalie_catch_our_ = load_one(kGoalieCatchOurFormationConf);
    set->kickin_our_ = load_one(kKickinOurFormationConf);
    set->setplay_opp_ = load_one(kSetplayOppFormationConf);
    set->setplay_our_ = load_one(kSetplayOurFormationConf);
    set->indirect_freekick_opp_ = load_one(kIndirectFreekickOppFormationConf);
    set->indirect_freekick_our_ = load_one(kIndirectFreekickOurFormationConf);

    return set;
}

} // namespace lisan_al_gaib::agent
