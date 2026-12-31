#include "lisan_al_gaib/agent/helios_player.hpp"

#include "iso_context.hpp"
#include "sample_player.hpp"

#include <stdexcept>
#include <utility>

namespace lisan_al_gaib::agent {

struct HeliosPlayer::Impl {
    iso::PlayerRuntimeCtx ctx;
    iso::SamplePlayer player;

    Impl(
        std::shared_ptr<const FormationSet> formations,
        std::shared_ptr<const KickTableData> kick_table_data
    )
        : ctx(),
          player(ctx) {
        ctx.formations = std::move(formations);
        ctx.kick_table_data = std::move(kick_table_data);
    }
};

HeliosPlayer::HeliosPlayer(
    std::shared_ptr<const FormationSet> formations,
    std::shared_ptr<const KickTableData> kick_table_data
)
    : impl_(std::make_unique<Impl>(std::move(formations), std::move(kick_table_data))) {}

HeliosPlayer::~HeliosPlayer() = default;
HeliosPlayer::HeliosPlayer(HeliosPlayer&&) noexcept = default;
HeliosPlayer& HeliosPlayer::operator=(HeliosPlayer&&) noexcept = default;

void HeliosPlayer::set_formations(std::shared_ptr<const FormationSet> formations) {
    impl_->ctx.formations = std::move(formations);
}

void HeliosPlayer::set_kick_table_data(std::shared_ptr<const KickTableData> kick_table_data) {
    impl_->ctx.kick_table_data = std::move(kick_table_data);
}

void HeliosPlayer::reset(const PlayerActorConfig& config) {
    if (!impl_->ctx.formations) {
        throw std::runtime_error("HeliosPlayer::reset requires a non-null FormationSet");
    }
    impl_->player.reset(config);
}

protocol::CmdInit HeliosPlayer::initial_command() const {
    return impl_->player.initialCommand();
}

void HeliosPlayer::on_observation(
    const protocol::ObsEvent& obs,
    std::vector<protocol::CmdPayload>& out_immediate_cmds
) {
    impl_->player.onObservation(obs, out_immediate_cmds);
}

void HeliosPlayer::decide(std::vector<protocol::CmdPayload>& out_cmds) {
    impl_->player.decide(out_cmds);
}

} // namespace lisan_al_gaib::agent
