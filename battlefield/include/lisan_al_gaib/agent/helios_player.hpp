#pragma once

#include "lisan_al_gaib/agent/actor.hpp"
#include "lisan_al_gaib/agent/formation_set.hpp"
#include "lisan_al_gaib/agent/kick_table_data.hpp"

#include <memory>
#include <vector>

namespace lisan_al_gaib::agent {

// 100% instance-owned, single-threaded HELIOS Base player actor.
// Zero mutable globals, zero static locals, zero thread_local, zero networking, zero s-expressions.
class HeliosPlayer final : public IPlayerActor {
public:
    explicit HeliosPlayer(
        std::shared_ptr<const FormationSet> formations = nullptr,
        std::shared_ptr<const KickTableData> kick_table_data = nullptr
    );
    ~HeliosPlayer() override;

    HeliosPlayer(const HeliosPlayer&) = delete;
    HeliosPlayer& operator=(const HeliosPlayer&) = delete;
    HeliosPlayer(HeliosPlayer&&) noexcept;
    HeliosPlayer& operator=(HeliosPlayer&&) noexcept;

    void set_formations(std::shared_ptr<const FormationSet> formations);
    void set_kick_table_data(std::shared_ptr<const KickTableData> kick_table_data);

    void reset(const PlayerActorConfig& config) override;
    [[nodiscard]] protocol::CmdInit initial_command() const override;
    void on_observation(
        const protocol::ObsEvent& obs,
        std::vector<protocol::CmdPayload>& out_immediate_cmds
    ) override;
    void decide(std::vector<protocol::CmdPayload>& out_cmds) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace lisan_al_gaib::agent
