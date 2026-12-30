#include <iostream>
#include <sstream>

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

    std::cout << "verify_ports_link OK: "
              << "rcss::net::Addr(port=" << addr.getPort() << "), "
              << "librcsc=" << rcsc::version() << ", "
              << "vec_r=" << pos.r() << ", "
              << "helios-base::{player,coach,trainer} constructed\n";
    return 0;
}
