#ifndef WET_01_AUTOFLEETREGISTRY_H
#define WET_01_AUTOFLEETREGISTRY_H

#include "AVLTree.h"

#include <memory>

// Per-operation high-resolution timing statistics (stored in nanoseconds).
struct OperationTiming {
    long long count = 0;
    long long minNs = 0;
    long long maxNs = 0;
    long long totalNs = 0;

    double avgNs() const {
        return count > 0 ? static_cast<double>(totalNs) / static_cast<double>(count) : 0.0;
    }

    void record(long long durationNs) {
        if (count == 0) {
            minNs = durationNs;
            maxNs = durationNs;
        } else {
            if (durationNs < minNs) {
                minNs = durationNs;
            }
            if (durationNs > maxNs) {
                maxNs = durationNs;
            }
        }
        totalNs += durationNs;
        ++count;
    }

    void reset() {
        count = 0;
        minNs = 0;
        maxNs = 0;
        totalNs = 0;
    }
};

// Aggregated timing metrics for the four timed AutoFleet API operations.
struct TimingMetrics {
    OperationTiming insert;
    OperationTiming remove;
    OperationTiming find;
    OperationTiming updateStatus;

    void reset() {
        insert.reset();
        remove.reset();
        find.reset();
        updateStatus.reset();
    }
};

// AutoFleet Registry facade built on top of AVLTree, instrumented with
// std::chrono::high_resolution_clock timing for INSERT, REMOVE, FIND, UPDATE_STATUS.
class AutoFleetRegistry {
public:
    explicit AutoFleetRegistry(int k = 1);
    ~AutoFleetRegistry();

    AutoFleetRegistry(const AutoFleetRegistry&) = delete;
    AutoFleetRegistry& operator=(const AutoFleetRegistry&) = delete;

    // Timed API operations (entry-to-exit wall-clock measurement via high_resolution_clock)
    void insert(int plate, VehicleStatus status);
    bool remove(int plate);
    FindResult find(int plate);
    bool updateStatus(int plate, VehicleStatus status);

    // Clears all tree nodes and resets both structural and timing metrics.
    void reset();

    // Inspection accessors
    const AVLTree& getTree() const;
    const TreeMetrics& getTreeMetrics() const;
    const TimingMetrics& getTimingMetrics() const;
    int getK() const;

private:
    std::unique_ptr<AVLTree> tree_;
    TimingMetrics timings_;
};

#endif // WET_01_AUTOFLEETREGISTRY_H
