#pragma once

#include "support/closed_loop.hpp"
#include "support/diff_reporter.hpp"
#include "support/snapshot_loader.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <stdexcept>

namespace lisan_al_gaib::test_support {

// Keep ten concurrent matches within the memory budget. Write the actual bytes
// to private temporary files and load expected outputs only after completion.
class FileCapture final : public runner::ArtifactSink {
    using File = std::unique_ptr<std::FILE, int (*)(std::FILE*)>;
    std::vector<File> files_;
    std::array<std::uint64_t, 2 * protocol::kNumAgents> counts_{};
    std::vector<std::byte> buffer_;
    std::string diagnostics_;

    void write(std::size_t slot) {
        if (std::fwrite(buffer_.data(), 1, buffer_.size(), files_[slot].get()) != buffer_.size())
            throw std::runtime_error("Cannot write temporary match capture");
    }

    template<class Event>
    void record(std::size_t slot, protocol::AgentId id, const Event& event) {
        buffer_.clear();
        protocol::append_record(buffer_, id.role, counts_[slot]++, event);
        write(slot);
    }

    std::vector<std::byte> read(std::size_t slot) {
        auto* file = files_[slot].get();
        const auto size = std::ftell(file);
        if (size < 0 || std::fseek(file, 0, SEEK_SET))
            throw std::runtime_error("Cannot rewind temporary match capture");
        std::vector<std::byte> data(size);
        if (std::fread(data.data(), 1, data.size(), file) != data.size())
            throw std::runtime_error("Cannot read temporary match capture");
        return data;
    }

public:
    void reset() override {
        ArtifactSink::reset();
        files_.clear();
        files_.reserve(counts_.size());
        counts_.fill(0);
        diagnostics_.clear();
        for (std::size_t i = 0; i < counts_.size(); ++i) {
            auto id = protocol::AgentId::from_canonical_index(i % protocol::kNumAgents);
            files_.emplace_back(std::tmpfile(), &std::fclose);
            if (!files_.back()) throw std::runtime_error("Cannot open temporary match capture");
            buffer_ = protocol::encode_trace_header(i < protocol::kNumAgents
                ? obs_stream(id).header : cmd_stream(id).header);
            write(i);
        }
    }

    void on_obs(protocol::AgentId id, const protocol::ObsEvent& event) override {
        record(id.canonical_index(), id, event);
    }
    void on_cmd(protocol::AgentId id, const protocol::CmdEvent& event) override {
        record(protocol::kNumAgents + id.canonical_index(), id, event);
    }
    void on_commit_diag(const protocol::CommitDiagRecord& rec) override {
        diagnostics_ += protocol::format_commit_diag_line(rec);
        diagnostics_ += '\n';
    }

    void verify(const SnapshotLoader& loader, const SeedIndexEntry& seed, const runner::MatchSession& match) {
        CAPTURE(seed.seed);
        REQUIRE(match.finished());
        auto result = match.result();
        REQUIRE(result.total_rounds == seed.commit_rounds);
        REQUIRE(result.final_cycle == seed.final_cycle);
        REQUIRE(result.score_left == seed.score_l);
        REQUIRE(result.score_right == seed.score_r);
        const auto snap = loader.load_seed(seed.seed, SnapshotComponent::All);
        auto check = [](const std::optional<std::string>& diff) {
            INFO(diff.value_or("OK"));
            REQUIRE_FALSE(diff.has_value());
        };
        check(diff_text_lines("commit_diag.jsonl", snap.commit_diag_raw, diagnostics_));
        check(diff_text_lines("match.rcg", snap.match_rcg, match_rcg()));
        for (std::size_t i = 0; i < protocol::kNumAgents; ++i) {
            const auto id = protocol::AgentId::from_canonical_index(i).to_string();
            check(diff_obs_streams(id, snap.obs_raw.at(id), read(i)));
            check(diff_cmd_streams(id, snap.cmd_raw.at(id), read(i + protocol::kNumAgents)));
        }
    }
};

} // namespace lisan_al_gaib::test_support
