#include "lisan_al_gaib/runner/match_pool.hpp"
#include "pool_access.hpp"

#include "lisan_al_gaib/agent/formation_set.hpp"
#include "lisan_al_gaib/agent/kick_table_data.hpp"

#include <boost/asio/post.hpp>
#include <boost/asio/thread_pool.hpp>

#include <algorithm>
#include <cfenv>
#include <future>
#include <limits>
#include <stdexcept>
#include <vector>

namespace lisan_al_gaib::runner {

struct MatchPool::Impl {
    std::atomic_flag busy{};
    std::vector<std::unique_ptr<MatchSession>> matches;
    std::shared_ptr<const agent::FormationSet> formations;
    std::shared_ptr<const agent::KickTableData> kicks;
    boost::asio::thread_pool workers;

    explicit Impl(std::size_t count) : workers(count) {}
};

MatchPool::MatchPool(std::size_t workers) {
    if (workers == 0) throw std::invalid_argument("MatchPool requires at least one worker");
    impl_ = std::make_unique<Impl>(workers);
}

MatchPool::~MatchPool() {
    impl_->workers.join();
}

std::size_t MatchPool::create_match(const MatchRunnerConfig& cfg, ArtifactSink* sink) {
    detail::PoolAccess access(&impl_->busy);
    if (sink && std::ranges::any_of(impl_->matches, [sink](const auto& m) { return m->capture() == sink; })) {
        throw std::invalid_argument("Each match requires a distinct artifact sink");
    }
    if (!impl_->formations) {
        impl_->formations = agent::FormationSet::load_from_dir(agent::FormationSet::default_formations_dir());
    }
    agent::AgentServerParams sp;
    agent::AgentPlayerParams pp;
    sp.apply(cfg.sim_config.server.to_obs_server_param(18));
    pp.apply(cfg.sim_config.player.to_obs_player_param(18));
    auto& kicks = impl_->kicks;
    if (!kicks || !kicks->matches(sp, pp)) kicks = agent::KickTableData::create(sp, pp);

    auto session = std::unique_ptr<MatchSession>(new MatchSession(cfg, sink, impl_->formations, kicks));
    session->pool_busy_ = &impl_->busy;
    impl_->matches.push_back(std::move(session));
    return impl_->matches.size() - 1;
}

void MatchPool::advance_all(std::size_t rounds) {
    // Keep the pool busy until even the last failing task has drained.
    // Workers exclusively own their assigned session during the batch.
    detail::PoolAccess access(&impl_->busy);
    if (!rounds) return;
    std::vector<std::future<void>> futures;
    futures.reserve(impl_->matches.size());
    std::exception_ptr failure;
    try {
        for (const auto& match : impl_->matches) {
            if (match->done()) continue;
            std::packaged_task<void()> task([session = match.get(), rounds] {
                if (std::fegetround() != FE_TONEAREST && std::fesetround(FE_TONEAREST) != 0) {
                    throw std::runtime_error("Unable to establish E1 worker rounding mode");
                }
                session->advance_exclusive(rounds);
            });
            auto result = task.get_future();
            boost::asio::post(impl_->workers, std::move(task));
            futures.push_back(std::move(result));
        }
    } catch (...) {
        failure = std::current_exception();
    }
    for (auto& future : futures) {
        try {
            future.get();
        } catch (...) {
            if (!failure) failure = std::current_exception();
        }
    }
    if (failure) std::rethrow_exception(failure);
}

void MatchPool::run_all() {
    advance_all(std::numeric_limits<std::size_t>::max());
}

const MatchSession& MatchPool::match(std::size_t id) const {
    detail::PoolAccess access(&impl_->busy);
    return *impl_->matches.at(id);
}

MatchSession& MatchPool::match(std::size_t id) {
    detail::PoolAccess access(&impl_->busy);
    return *impl_->matches.at(id);
}

std::size_t MatchPool::size() const {
    detail::PoolAccess access(&impl_->busy);
    return impl_->matches.size();
}

} // namespace lisan_al_gaib::runner
