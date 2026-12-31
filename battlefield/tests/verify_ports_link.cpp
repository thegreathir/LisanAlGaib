#include <array>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string_view>

// rcssserver exported libraries
#include <rcss/vector.h>
#include <rcss/net/addr.hpp>
#include <rcss/conf/streamstatushandler.hpp>
#include <rcss/gzip/gzstream.hpp>
#include <rcss/clang/clangmsgbuilder.h>

// librcsc exported library
#include <rcsc/version.h>
#include <rcsc/geom/vector_2d.h>

// helios-base exported libraries
#include "sample_player.h"
#include "sample_coach.h"
#include "sample_trainer.h"

int main() {
    // 1. Verify rcssserver libraries link & execute
    rcss::net::Addr addr(6000);
    std::ostringstream status_out;
    rcss::conf::StreamStatusHandler status_handler(status_out);
    rcss::gz::gzostream gzos(status_out);
    rcss::clang::MsgBuilder clang_builder;
    (void)status_handler;
    (void)gzos;
    (void)clang_builder;

    // 2. Verify librcsc library & runtime version check
    if (!rcsc::check_library_version()) {
        std::cerr << "librcsc version mismatch: header=" << RCSC_VERSION_STRING
                  << " library=" << rcsc::version() << "\n";
        return 1;
    }
    rcsc::Vector2D pos(10.0, 20.0);

    // 3. Verify helios-base player, coach, and trainer libraries construct cleanly
    SamplePlayer player;
    SampleCoach coach;
    SampleTrainer trainer;
    (void)player;
    (void)coach;
    (void)trainer;

    // 4. Verify single canonical HELIOS_BASE_DATADIR formations-dt installation
    const std::filesystem::path formations_dt =
        std::filesystem::path(HELIOS_BASE_DATADIR_PATH) / "formations-dt";
    constexpr std::array<std::string_view, 13> kRequiredFormations = {
        "before-kick-off.conf",
        "normal-formation.conf",
        "defense-formation.conf",
        "offense-formation.conf",
        "goal-kick-opp.conf",
        "goal-kick-our.conf",
        "goalie-catch-opp.conf",
        "goalie-catch-our.conf",
        "kickin-our-formation.conf",
        "setplay-opp-formation.conf",
        "setplay-our-formation.conf",
        "indirect-freekick-opp-formation.conf",
        "indirect-freekick-our-formation.conf",
    };
    for (std::string_view name : kRequiredFormations) {
        const auto p = formations_dt / name;
        if (!std::filesystem::is_regular_file(p)) {
            std::cerr << "Missing canonical formation file: " << p << "\n";
            return 1;
        }
    }
    if (std::filesystem::exists(formations_dt / "kick-table")) {
        std::cerr << "Forbidden kick-table found in " << formations_dt << "\n";
        return 1;
    }

    std::cout << "verify_ports_link OK: "
              << "rcss::net::Addr(port=" << addr.getPort() << "), "
              << "librcsc=" << rcsc::version() << ", "
              << "vec_r=" << pos.r() << ", "
              << "helios-base::{player,coach,trainer} constructed, "
              << "formations_dt=" << formations_dt << " (13/13 verified)\n";
    return 0;
}
