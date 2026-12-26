#include "AutoFleetRegistry.h"

#include <chrono>

using Clock = std::chrono::high_resolution_clock;

AutoFleetRegistry::AutoFleetRegistry(int k)
    : tree_(std::make_unique<AVLTree>(k)), timings_() {}

AutoFleetRegistry::~AutoFleetRegistry() = default;

void AutoFleetRegistry::insert(int plate, VehicleStatus status) {
    const auto start = Clock::now();
    tree_->insert(plate, status);
    const auto end = Clock::now();
    const auto elapsedNs = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    timings_.insert.record(elapsedNs);
}

bool AutoFleetRegistry::remove(int plate) {
    const auto start = Clock::now();
    const bool removed = tree_->remove(plate);
    const auto end = Clock::now();
    const auto elapsedNs = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    timings_.remove.record(elapsedNs);
    return removed;
}

FindResult AutoFleetRegistry::find(int plate) {
    const auto start = Clock::now();
    const FindResult result = tree_->find(plate);
    const auto end = Clock::now();
    const auto elapsedNs = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    timings_.find.record(elapsedNs);
    return result;
}

bool AutoFleetRegistry::updateStatus(int plate, VehicleStatus status) {
    const auto start = Clock::now();
    const bool updated = tree_->updateStatus(plate, status);
    const auto end = Clock::now();
    const auto elapsedNs = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    timings_.updateStatus.record(elapsedNs);
    return updated;
}

void AutoFleetRegistry::reset() {
    tree_->reset();
    timings_.reset();
}

const AVLTree& AutoFleetRegistry::getTree() const {
    return *tree_;
}

const TreeMetrics& AutoFleetRegistry::getTreeMetrics() const {
    return tree_->getMetrics();
}

const TimingMetrics& AutoFleetRegistry::getTimingMetrics() const {
    return timings_;
}

int AutoFleetRegistry::getK() const {
    return tree_->getK();
}
