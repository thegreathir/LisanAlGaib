#include "lisan_al_gaib/runner/artifact_sink.hpp"

namespace lisan_al_gaib::runner {

ArtifactSink::ArtifactSink(
    bool record_streams,
    bool record_ulg6,
    bool record_commit_diag
)
    : record_streams_(record_streams),
      record_ulg6_(record_ulg6),
      record_commit_diag_(record_commit_diag) {
    reset();
}

void ArtifactSink::reset() {
    for (std::size_t i = 0; i < protocol::kNumAgents; ++i) {
        const auto aid = protocol::AgentId::from_canonical_index(i);
        obs_streams_[i].header = protocol::TraceHeader{
            protocol::kTraceSchemaVersion,
            aid.side,
            aid.uniform,
            protocol::Direction::Obs,
            aid.role,
            0
        };
        obs_streams_[i].events.clear();

        cmd_streams_[i].header = protocol::TraceHeader{
            protocol::kTraceSchemaVersion,
            aid.side,
            aid.uniform,
            protocol::Direction::Cmd,
            aid.role,
            0
        };
        cmd_streams_[i].events.clear();
    }
    commit_diag_.clear();
#ifdef LISAN_AL_GAIB_HAS_ULG6
    ulg6_.reset();
#endif
}

void ArtifactSink::on_obs(protocol::AgentId aid, const protocol::ObsEvent& ev) {
    if (record_streams_) {
        obs_streams_[aid.canonical_index()].events.push_back(ev);
    }
}

void ArtifactSink::on_cmd(protocol::AgentId aid, const protocol::CmdEvent& ev) {
    if (record_streams_) {
        cmd_streams_[aid.canonical_index()].events.push_back(ev);
    }
}

void ArtifactSink::on_commit_diag(const protocol::CommitDiagRecord& rec) {
    if (record_commit_diag_) {
        commit_diag_.push_back(rec);
    }
}

const protocol::ObsStream& ArtifactSink::obs_stream(protocol::AgentId aid) const noexcept {
    return obs_streams_[aid.canonical_index()];
}

const protocol::CmdStream& ArtifactSink::cmd_stream(protocol::AgentId aid) const noexcept {
    return cmd_streams_[aid.canonical_index()];
}

} // namespace lisan_al_gaib::runner
