#ifndef WET_01_AVLTREE_H
#define WET_01_AVLTREE_H

#include <memory> // Only permitted std header for memory ownership (std::unique_ptr)

// Vehicle dispatch status stored in each AutoFleet registry node.
enum class VehicleStatus {
    IDLE,
    EN_ROUTE,
    CHARGING
};

inline const char* vehicleStatusToCString(VehicleStatus status) {
    switch (status) {
        case VehicleStatus::IDLE:
            return "IDLE";
        case VehicleStatus::EN_ROUTE:
            return "EN_ROUTE";
        case VehicleStatus::CHARGING:
            return "CHARGING";
    }
    return "UNKNOWN";
}

// Result returned by FIND(plate).
struct FindResult {
    bool found = false;
    int plate = 0;
    VehicleStatus status = VehicleStatus::IDLE;
};

// AVL / k-AVL tree node.
// All tree links MUST remain raw pointers so every pointer reassignment
// is explicit and accurately counted in TreeMetrics.
struct AVLNode {
    int plate;
    VehicleStatus status;
    int height;        // Leaf height = 0; empty subtree height = -1
    AVLNode* left;
    AVLNode* right;
    AVLNode* parent;

    AVLNode(int licensePlate, VehicleStatus vehicleStatus)
        : plate(licensePlate),
          status(vehicleStatus),
          height(0),
          left(nullptr),
          right(nullptr),
          parent(nullptr) {}
};

// Structural and operational counters required by the specification.
struct TreeMetrics {
    long long nodeCount = 0;               // Current number of vehicles (n)
    long long nodesVisitedSearch = 0;      // Nodes examined during FIND or UPDATE_STATUS
    long long nodesVisitedUpdate = 0;      // Nodes examined along INSERT / REMOVE path
    long long singleRotations = 0;         // Number of single rotations performed (LL/RR = 1, LR/RL = 2)
    long long balancingPointerChanges = 0; // Parent/child/root pointer changes caused by rotations (old != new)
    long long ordinaryPointerChanges = 0;  // Child/root pointer changes during ordinary BST insert/remove (old != new)
    long long heightUpdates = 0;           // Times a node's stored height value actually changes
    int currentHeight = -1;                // Current tree height (-1 when empty, 0 for single leaf)
    int maxObservedHeight = -1;            // Maximum tree height observed during the session

    void reset() {
        nodeCount = 0;
        nodesVisitedSearch = 0;
        nodesVisitedUpdate = 0;
        singleRotations = 0;
        balancingPointerChanges = 0;
        ordinaryPointerChanges = 0;
        heightUpdates = 0;
        currentHeight = -1;
        maxObservedHeight = -1;
    }
};

// Standard AVL (k = 1) and generalized k-AVL (k >= 1) binary search tree.
// Constraint: No std containers or helpers inside this class (except std::unique_ptr for ownership).
class AVLTree {
public:
    explicit AVLTree(int k = 1);
    ~AVLTree();

    AVLTree(const AVLTree&) = delete;
    AVLTree& operator=(const AVLTree&) = delete;

    // Core AutoFleet tree operations (to be implemented in AVLTree.cpp):
    // - INSERT(plate, status): O(log n). Updates status in place if plate already exists.
    void insert(int plate, VehicleStatus status);

    // - REMOVE(plate): O(log n). Removes node if present; returns true if removed, false otherwise.
    bool remove(int plate);

    // - FIND(plate): O(log n). Returns vehicle record or FindResult{found = false}.
    FindResult find(int plate);

    // - UPDATE_STATUS(plate, status): O(log n). Updates status in place with no structural changes.
    bool updateStatus(int plate, VehicleStatus status);

    // - RESET(): O(n). Frees all nodes and resets all structural metrics without destroying this object.
    void reset();

    // Read-only accessors for serialization, telemetry, and testing.
    const AVLNode* getRoot() const;
    const TreeMetrics& getMetrics() const;
    int getK() const;
    bool isEmpty() const;

private:
    AVLNode* root_ = nullptr; // Raw pointer to root node
    int k_ = 1;               // Balance relaxation threshold: |h(L) - h(R)| <= k_
    TreeMetrics metrics_;

    // -------------------------------------------------------------------------
    // Suggested private helper stubs (implement in AVLTree.cpp).
    // You are free to adjust signatures or add helpers as you design your tree.
    // -------------------------------------------------------------------------

    // Pointer-assignment helpers that only increment metrics when old_ptr != new_ptr.
    void setBalancingPtr(AVLNode*& slot, AVLNode* newPtr);
    void setOrdinaryPtr(AVLNode*& slot, AVLNode* newPtr);

    // Returns -1 if node == nullptr, otherwise node->height.
    static int nodeHeight(const AVLNode* node);

    // Returns h(node->left) - h(node->right), or 0 if node == nullptr.
    static int balanceFactor(const AVLNode* node);

    // Recomputes node->height from its children; increments metrics_.heightUpdates
    // only when the stored height value actually changes. Returns true if changed.
    bool updateHeight(AVLNode* node);

    // Single left rotation around pivot `x` (RR / first step of LR).
    // Must update heights, parent/child/root pointers, singleRotations, and balancingPointerChanges.
    AVLNode* rotateLeft(AVLNode* x);

    // Single right rotation around pivot `y` (LL / first step of RL).
    // Must update heights, parent/child/root pointers, singleRotations, and balancingPointerChanges.
    AVLNode* rotateRight(AVLNode* y);

    // Checks |BF(node)| > k_ and performs LL, LR, RR, or RL rebalancing as needed.
    // Returns the new root of this rebalanced subtree.
    AVLNode* rebalance(AVLNode* node);

    // Walks from `start` up to `root_`, rebalancing and updating heights along the path.
    // Stops early whenever a subtree's height after rebalancing/updating is unchanged.
    void rebalanceUp(AVLNode* start);

    // Syncs metrics_.currentHeight and metrics_.maxObservedHeight from root_.
    void syncTreeHeight();

    // Finds the in-order successor of `node` (leftmost node in `node->right`),
    // counting each examined node in metrics_.nodesVisitedUpdate.
    AVLNode* findSuccessor(AVLNode* node);

    // Recursively (or iteratively) frees all nodes in the subtree rooted at `node`.
    void clearSubtree(AVLNode* node);
};

// Part B parametric alias: KAVLTree(int k) generalizes standard AVL (k = 1) to any k >= 1.
using KAVLTree = AVLTree;

#endif // WET_01_AVLTREE_H
