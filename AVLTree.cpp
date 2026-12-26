#include "AVLTree.h"

// =============================================================================
// AVLTree Implementation Stubs (Part A: k = 1, Part B: configurable k >= 1)
//
// Rules reminder:
// - Do NOT use std containers or helpers (no std::max, std::abs, std::vector, etc.).
// - Only std::unique_ptr is allowed for memory ownership; all tree links remain raw pointers.
// - Height convention: empty tree = -1, leaf node = 0.
// - Balance factor convention: BF(v) = h(v->left) - h(v->right).
// - Pointer change metrics: only increment when old_ptr != new_ptr.
// =============================================================================

AVLTree::AVLTree(int k) : root_(nullptr), k_(k >= 1 ? k : 1), metrics_() {}

AVLTree::~AVLTree() {
    clearSubtree(root_);
    root_ = nullptr;
}

const AVLNode* AVLTree::getRoot() const {
    return root_;
}

const TreeMetrics& AVLTree::getMetrics() const {
    return metrics_;
}

int AVLTree::getK() const {
    return k_;
}

bool AVLTree::isEmpty() const {
    return root_ == nullptr;
}

void AVLTree::insert(int plate, VehicleStatus status) {
    if (root_ == nullptr) {
        AVLNode* new_node = new AVLNode(plate, status);
        setOrdinaryPtr(root_, new_node);
        metrics_.nodeCount += 1;
        syncTreeHeight();
        return;
    }

    AVLNode* curr = root_;
    while (curr != nullptr) {
        metrics_.nodesVisitedUpdate += 1;
        if (curr->plate == plate) {
            curr->status = status;
            return;
        }
        if (plate > curr->plate) {
            if (curr->right == nullptr) {
                AVLNode* new_node = new AVLNode(plate, status);
                setOrdinaryPtr(curr->right, new_node);
                setOrdinaryPtr(new_node->parent, curr);
                metrics_.nodeCount += 1;
                break;
            }
            curr = curr->right;
        }
        else if (plate < curr->plate) {
            if (curr->left == nullptr) {
                AVLNode* new_node = new AVLNode(plate, status);
                setOrdinaryPtr(curr->left, new_node);
                setOrdinaryPtr(new_node->parent, curr);
                metrics_.nodeCount += 1;
                break;
            }
            curr = curr->left;
        }
    }
    rebalanceUp(curr);
}

bool AVLTree::remove(int plate) {
    AVLNode* curr = root_;
    AVLNode* target;
    while (curr != nullptr) {
        metrics_.nodesVisitedUpdate += 1;
        if (curr->plate == plate) {
            if(curr->left != nullptr && curr->right != nullptr){ // 2 children case
                target = findSuccessor(curr);
                curr->plate = target->plate;
                curr->status = target->status;
            }else {
                target = curr;
            }
            AVLNode* child = (target->left != nullptr) ? target->left : target->right;
            AVLNode* parent = target->parent;
            if (parent == nullptr) {
                setOrdinaryPtr(root_, child);
            } else if (parent->left == target) {
                setOrdinaryPtr(parent->left, child);
            } else {
                setOrdinaryPtr(parent->right, child);
            }
            if (child != nullptr) setOrdinaryPtr(child->parent, parent);
            delete target;
            metrics_.nodeCount -= 1;
            rebalanceUp(parent);
            return true;
        }
        if (plate > curr->plate) curr = curr->right;
        else if (plate < curr->plate) curr = curr->left;
    }
    return false;
}

FindResult AVLTree::find(int plate) {
    AVLNode* curr = root_;
    while (curr != nullptr) {
        metrics_.nodesVisitedSearch += 1;
        if (curr->plate == plate) return FindResult{true,curr->plate,curr->status};
        if (plate > curr->plate) curr = curr->right;
        else if (plate < curr->plate) curr = curr->left;
    }
    return FindResult{false,0,VehicleStatus::IDLE};
}

bool AVLTree::updateStatus(int plate, VehicleStatus status) {
    AVLNode* curr = root_;
    while (curr != nullptr) {
        metrics_.nodesVisitedSearch += 1;
        if (curr->plate == plate) {
            curr->status = status;
            return true;
        }
        if (plate > curr->plate) curr = curr->right;
        else if (plate < curr->plate) curr = curr->left;
    }
    return false;
}

void AVLTree::reset() {
    clearSubtree(root_);
    root_ = nullptr;
    metrics_.reset();
}

// =============================================================================
// Private Helper Stubs
// =============================================================================

void AVLTree::setBalancingPtr(AVLNode*& slot, AVLNode* newPtr) {
    if (slot != newPtr) {
        slot = newPtr;
        metrics_.balancingPointerChanges += 1;
    }
}

void AVLTree::setOrdinaryPtr(AVLNode*& slot, AVLNode* newPtr) {
    if (slot != newPtr) {
        slot = newPtr;
        metrics_.ordinaryPointerChanges += 1;
    }
}

int AVLTree::nodeHeight(const AVLNode* node) {
    if (node == nullptr) return -1;
    return node->height;
}

int AVLTree::balanceFactor(const AVLNode* node) {
    if (node == nullptr) return 0;
    int left_height = nodeHeight(node->left);
    int right_height = nodeHeight(node->right);
    return left_height - right_height;
}

bool AVLTree::updateHeight(AVLNode* node) {
    if (node == nullptr) return false;
    int left_height = nodeHeight(node->left);
    int right_height = nodeHeight(node->right);
    int higher_side = left_height > right_height ? left_height : right_height;
    int new_height = higher_side+1;
    if (new_height != node->height) {
        metrics_.heightUpdates += 1;
        node->height = new_height;
        return true;
    }
    return false;
}

AVLNode* AVLTree::rotateLeft(AVLNode* x) {
    if (x == nullptr || x->right == nullptr) return x;
    // x becomes the left child of the focus node (pivot right)
    AVLNode* parent = x->parent; // stays on top
    AVLNode* new_root = x->right; // This is the new root of the subtree
    AVLNode* middle_subtree = x->right->left; // Becomes x right child

    // new subroot <-> x parent + root handling
    setBalancingPtr(new_root->parent, parent);
    if (new_root->parent == nullptr) {
        setBalancingPtr(root_,new_root);
    }else {
        if (parent->right == x) {
            setBalancingPtr(parent->right, new_root);
        } else {
            setBalancingPtr(parent->left, new_root);
        }
    }

    setBalancingPtr(x->parent, new_root);
    setBalancingPtr(new_root->left, x);

    setBalancingPtr(x->right, middle_subtree);
    if (middle_subtree != nullptr)
        setBalancingPtr(middle_subtree->parent, x);

    updateHeight(x);
    updateHeight(new_root);
    metrics_.singleRotations += 1;
    return new_root;
}

AVLNode* AVLTree::rotateRight(AVLNode* y) {
    if (y == nullptr || y->left == nullptr) return y;
    // y becomes the right child of the new_root (pivot left)
    AVLNode* parent = y->parent; // stays on top
    AVLNode* new_root = y->left; // This is the new root of the subtree
    AVLNode* middle_subtree = y->left->right; // Becomes y left child

    // Parent <-> new_root
    setBalancingPtr(new_root->parent, parent);
    if (new_root->parent == nullptr) {
        setBalancingPtr(root_, new_root);
    }else {
        if (parent->right == y) {
            setBalancingPtr(parent->right, new_root);
        } else {
            setBalancingPtr(parent->left, new_root);
        }
    }

    // new_root <-> y
    setBalancingPtr(y->parent, new_root);
    setBalancingPtr(new_root->right, y);

    // y <-> middle_subtree
    setBalancingPtr(y->left, middle_subtree);
    if (middle_subtree != nullptr)
        setBalancingPtr(middle_subtree->parent, y);

    updateHeight(y);
    updateHeight(new_root);
    this->metrics_.singleRotations += 1;
    return new_root;
}

AVLNode* AVLTree::rebalance(AVLNode* node) {
    if (node == nullptr) return nullptr;
    const int bf = balanceFactor(node);
    if (bf >= -k_ && bf <= k_) return node;
    if (bf > k_) {
        if (balanceFactor(node->left) < 0) { //LR
            rotateLeft(node->left);
        }
        return rotateRight(node); // both LR and LL ends with rotate right
    }
    if (bf < -k_) {
        if (balanceFactor(node->right) > 0) { // RL
            rotateRight(node->right);
        }
        return rotateLeft(node); // both RL and RR ends with rotate left
    }
    return node;
}

void AVLTree::rebalanceUp(AVLNode* start) {
    AVLNode* curr = start;
    AVLNode* sub_root;
    while (curr != nullptr) {
        sub_root = rebalance(curr);
        updateHeight(sub_root);
        curr = sub_root->parent;
    }
    syncTreeHeight();
}

void AVLTree::syncTreeHeight() {
    metrics_.currentHeight = nodeHeight(root_);
    if (metrics_.currentHeight > metrics_.maxObservedHeight) {
        metrics_.maxObservedHeight = metrics_.currentHeight;
    }
}

AVLNode* AVLTree::findSuccessor(AVLNode* node) {
    if (node == nullptr || node->right == nullptr) {
        return nullptr;
    }
    AVLNode* curr = node->right;
    metrics_.nodesVisitedUpdate += 1;
    while (curr->left != nullptr) {
        curr = curr->left;
        metrics_.nodesVisitedUpdate += 1;
    }
    return curr;
}

void AVLTree::clearSubtree(AVLNode* node) {
    if (node == nullptr) return;
    clearSubtree(node->left);
    clearSubtree(node->right);
    delete node;
}
