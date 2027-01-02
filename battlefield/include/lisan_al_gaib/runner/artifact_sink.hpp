#pragma once

#include "lisan_al_gaib/protocol/cmd_events.hpp"
#include "lisan_al_gaib/protocol/commit_diag.hpp"
#include "lisan_al_gaib/protocol/obs_events.hpp"
#include "lisan_al_gaib/protocol/trace_v1.hpp"
#include "lisan_al_gaib/protocol/types.hpp"

#ifdef LISAN_AL_GAIB_HAS_ULG6
#include "lisan_al_gaib/ulg6/ulg6_writer.hpp"
#endif

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace lisan_al_gaib::runner {

// Optional, 100% instance-owned recorder for all 49 mandatory Profile E1 artifacts
// (match.rcg + 24 .obs streams + 24 .cmd streams) plus commit_diag records.
class ArtifactSink {
public:
    explicit ArtifactSink(
        bool record_streams = true,
        bool record_ulg6 = true,
        bool record_commit_diag = true
    );

    virtual ~ArtifactSink() = default;
    virtual void reset();

    [[nodiscard]] bool record_streams() const noexcept { return record_streams_; }
    [[nodiscard]] bool record_ulg6() const noexcept { return record_ulg6_; }
    [[nodiscard]] bool record_commit_diag() const noexcept { return record_commit_diag_; }

    virtual void on_obs(protocol::AgentId aid, const protocol::ObsEvent& ev);
    virtual void on_cmd(protocol::AgentId aid, const protocol::CmdEvent& ev);
    virtual void on_commit_diag(const protocol::CommitDiagRecord& rec);

    [[nodiscard]] const protocol::ObsStream& obs_stream(protocol::AgentId aid) const noexcept;
    [[nodiscard]] const protocol::CmdStream& cmd_stream(protocol::AgentId aid) const noexcept;
    [[nodiscard]] const std::vector<protocol::CommitDiagRecord>& commit_diag() const noexcept {
        return commit_diag_;
    }

#ifdef LISAN_AL_GAIB_HAS_ULG6
    [[nodiscard]] ulg6::Ulg6Writer& ulg6_writer() noexcept { return ulg6_; }
    [[nodiscard]] const ulg6::Ulg6Writer& ulg6_writer() const noexcept { return ulg6_; }
    [[nodiscard]] std::string match_rcg() const { return ulg6_.str(); }
#endif

private:
    bool record_streams_ = true;
    bool record_ulg6_ = true;
    bool record_commit_diag_ = true;

    std::array<protocol::ObsStream, protocol::kNumAgents> obs_streams_{};
    std::array<protocol::CmdStream, protocol::kNumAgents> cmd_streams_{};
    std::vector<protocol::CommitDiagRecord> commit_diag_;

#ifdef LISAN_AL_GAIB_HAS_ULG6
    ulg6::Ulg6Writer ulg6_;
#endif
};

} // namespace lisan_al_gaib::runner
