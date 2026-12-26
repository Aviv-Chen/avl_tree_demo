#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using SocketHandle = SOCKET;
constexpr SocketHandle INVALID_SOCK = INVALID_SOCKET;
inline void closeSocket(SocketHandle s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketHandle = int;
constexpr SocketHandle INVALID_SOCK = -1;
inline void closeSocket(SocketHandle s) { close(s); }
#endif

#include "AutoFleetRegistry.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <climits>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr int kMaxVisualDepth = 8; // Supports trees up to height 8 (levels 0..8)
constexpr int kMaxSerializedNodes = 1024;
constexpr std::size_t kMaxRecentLogs = 120;

struct CommandOutcome {
    bool ok = true;
    std::string command;
    std::string message;
    bool hasHighlightPlate = false;
    int highlightPlate = 0;
};

struct BatchSummary {
    bool active = false;
    int executed = 0;
    int errors = 0;
};

struct ServerContext {
    AutoFleetRegistry registry1; // Engine 1: Standard AVL (default k = 1)
    AutoFleetRegistry registry2; // Engine 2: Relaxed k-AVL (default k = 4)
    std::vector<std::string> commandHistory;
    std::deque<CommandOutcome> recentLogs;
    CommandOutcome lastOutcome{true, "", "Ready. Waiting for commands.", false, 0};
    BatchSummary lastBatch{};

    explicit ServerContext(int k1, int k2 = 4) : registry1(k1), registry2(k2) {}

    void pushLog(const CommandOutcome& outcome) {
        lastOutcome = outcome;
        recentLogs.push_back(outcome);
        while (recentLogs.size() > kMaxRecentLogs) {
            recentLogs.pop_front();
        }
    }
};

std::string trim(const std::string& s) {
    std::size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    std::size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string toUpper(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return s;
}

bool parseIntStrict(const std::string& token, int& out) {
    if (token.empty()) {
        return false;
    }
    try {
        std::size_t idx = 0;
        long long val = std::stoll(token, &idx, 10);
        if (idx != token.size()) {
            return false;
        }
        if (val < INT_MIN || val > INT_MAX) {
            return false;
        }
        out = static_cast<int>(val);
        return true;
    } catch (...) {
        return false;
    }
}

bool parseStatus(const std::string& token, VehicleStatus& out) {
    const std::string upper = toUpper(token);
    if (upper == "IDLE") {
        out = VehicleStatus::IDLE;
        return true;
    }
    if (upper == "EN_ROUTE") {
        out = VehicleStatus::EN_ROUTE;
        return true;
    }
    if (upper == "CHARGING") {
        out = VehicleStatus::CHARGING;
        return true;
    }
    return false;
}

bool isCommentOrBlank(const std::string& trimmedLine) {
    if (trimmedLine.empty()) {
        return true;
    }
    if (trimmedLine[0] == '#') {
        return true;
    }
    if (trimmedLine.size() >= 2 && trimmedLine[0] == '/' && trimmedLine[1] == '/') {
        return true;
    }
    return false;
}

CommandOutcome executeSingleCommand(ServerContext& ctx, const std::string& rawLine) {
    const std::string line = trim(rawLine);
    if (isCommentOrBlank(line)) {
        return CommandOutcome{true, line, "Ignored empty/comment line.", false, 0};
    }

    std::istringstream iss(line);
    std::vector<std::string> tokens;
    std::string tok;
    while (iss >> tok) {
        tokens.push_back(tok);
    }

    const std::string op = toUpper(tokens[0]);

    if (op == "INSERT") {
        if (tokens.size() != 3) {
            return CommandOutcome{false, line, "Usage: INSERT <plate> <IDLE|EN_ROUTE|CHARGING>", false, 0};
        }
        int plate = 0;
        VehicleStatus status = VehicleStatus::IDLE;
        if (!parseIntStrict(tokens[1], plate)) {
            return CommandOutcome{false, line, "Invalid integer plate: " + tokens[1], false, 0};
        }
        if (!parseStatus(tokens[2], status)) {
            return CommandOutcome{false, line, "Invalid status (expected IDLE, EN_ROUTE, or CHARGING): " + tokens[2], false, 0};
        }
        ctx.registry1.insert(plate, status);
        ctx.registry2.insert(plate, status);
        return CommandOutcome{
            true,
            line,
            "INSERT " + std::to_string(plate) + " -> " + vehicleStatusToCString(status),
            true,
            plate
        };
    }

    if (op == "REMOVE") {
        if (tokens.size() != 2) {
            return CommandOutcome{false, line, "Usage: REMOVE <plate>", false, 0};
        }
        int plate = 0;
        if (!parseIntStrict(tokens[1], plate)) {
            return CommandOutcome{false, line, "Invalid integer plate: " + tokens[1], false, 0};
        }
        const bool removed1 = ctx.registry1.remove(plate);
        const bool removed2 = ctx.registry2.remove(plate);
        const bool removed = removed1 || removed2;
        return CommandOutcome{
            true,
            line,
            removed ? ("REMOVED plate " + std::to_string(plate))
                    : ("NOT_FOUND (no change): plate " + std::to_string(plate)),
            false,
            0
        };
    }

    if (op == "FIND") {
        if (tokens.size() != 2) {
            return CommandOutcome{false, line, "Usage: FIND <plate>", false, 0};
        }
        int plate = 0;
        if (!parseIntStrict(tokens[1], plate)) {
            return CommandOutcome{false, line, "Invalid integer plate: " + tokens[1], false, 0};
        }
        const FindResult res1 = ctx.registry1.find(plate);
        const FindResult res2 = ctx.registry2.find(plate);
        (void)res2;
        if (res1.found) {
            return CommandOutcome{
                true,
                line,
                "FOUND plate " + std::to_string(res1.plate) + " | status=" + vehicleStatusToCString(res1.status),
                true,
                res1.plate
            };
        }
        return CommandOutcome{true, line, "NOT_FOUND: plate " + std::to_string(plate), false, 0};
    }

    if (op == "UPDATE_STATUS") {
        if (tokens.size() != 3) {
            return CommandOutcome{false, line, "Usage: UPDATE_STATUS <plate> <IDLE|EN_ROUTE|CHARGING>", false, 0};
        }
        int plate = 0;
        VehicleStatus status = VehicleStatus::IDLE;
        if (!parseIntStrict(tokens[1], plate)) {
            return CommandOutcome{false, line, "Invalid integer plate: " + tokens[1], false, 0};
        }
        if (!parseStatus(tokens[2], status)) {
            return CommandOutcome{false, line, "Invalid status (expected IDLE, EN_ROUTE, or CHARGING): " + tokens[2], false, 0};
        }
        const bool updated1 = ctx.registry1.updateStatus(plate, status);
        const bool updated2 = ctx.registry2.updateStatus(plate, status);
        if (updated1 || updated2) {
            return CommandOutcome{
                true,
                line,
                "UPDATED plate " + std::to_string(plate) + " -> " + vehicleStatusToCString(status),
                true,
                plate
            };
        }
        return CommandOutcome{true, line, "NOT_FOUND: plate " + std::to_string(plate), false, 0};
    }

    if (op == "RESET") {
        if (tokens.size() != 1) {
            return CommandOutcome{false, line, "Usage: RESET", false, 0};
        }
        ctx.registry1.reset();
        ctx.registry2.reset();
        return CommandOutcome{true, line, "RESET complete. Both trees cleared and all metrics zeroed.", false, 0};
    }

    return CommandOutcome{false, line, "Unknown command: " + tokens[0], false, 0};
}

// =============================================================================
// JSON Serialization
// =============================================================================

std::string jsonEscape(const std::string& input) {
    std::ostringstream oss;
    oss << '"';
    for (unsigned char c : input) {
        switch (c) {
            case '"':  oss << "\\\""; break;
            case '\\': oss << "\\\\"; break;
            case '\b': oss << "\\b";  break;
            case '\f': oss << "\\f";  break;
            case '\n': oss << "\\n";  break;
            case '\r': oss << "\\r";  break;
            case '\t': oss << "\\t";  break;
            default:
                if (c < 0x20) {
                    oss << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                        << static_cast<int>(c) << std::dec;
                } else {
                    oss << static_cast<char>(c);
                }
                break;
        }
    }
    oss << '"';
    return oss.str();
}

void serializeNodeJson(const AVLNode* node,
                       int depth,
                       int& serializedCount,
                       bool& truncated,
                       std::ostringstream& oss) {
    if (node == nullptr) {
        oss << "null";
        return;
    }
    if (depth > kMaxVisualDepth || serializedCount >= kMaxSerializedNodes) {
        truncated = true;
        oss << "null";
        return;
    }

    ++serializedCount;
    const int leftH = node->left ? node->left->height : -1;
    const int rightH = node->right ? node->right->height : -1;
    const int bf = leftH - rightH;

    oss << "{"
        << "\"plate\":" << node->plate << ","
        << "\"status\":" << jsonEscape(vehicleStatusToCString(node->status)) << ","
        << "\"height\":" << node->height << ","
        << "\"bf\":" << bf << ","
        << "\"left\":";
    serializeNodeJson(node->left, depth + 1, serializedCount, truncated, oss);
    oss << ",\"right\":";
    serializeNodeJson(node->right, depth + 1, serializedCount, truncated, oss);
    oss << "}";
}

void serializeTimingJson(const OperationTiming& t, std::ostringstream& oss) {
    oss << "{"
        << "\"count\":" << t.count << ","
        << "\"minNs\":" << t.minNs << ","
        << "\"maxNs\":" << t.maxNs << ","
        << "\"avgNs\":" << std::fixed << std::setprecision(2) << t.avgNs() << ","
        << "\"totalNs\":" << t.totalNs
        << "}";
}

void serializeOutcomeJson(const CommandOutcome& o, std::ostringstream& oss) {
    oss << "{"
        << "\"ok\":" << (o.ok ? "true" : "false") << ","
        << "\"command\":" << jsonEscape(o.command) << ","
        << "\"message\":" << jsonEscape(o.message) << ","
        << "\"highlightPlate\":" << (o.hasHighlightPlate ? std::to_string(o.highlightPlate) : "null")
        << "}";
}

void computeTreeDepthSums(const AVLNode* node, int depth, long long& sumDepth, long long& count) {
    if (node == nullptr) {
        return;
    }
    sumDepth += depth;
    ++count;
    computeTreeDepthSums(node->left, depth + 1, sumDepth, count);
    computeTreeDepthSums(node->right, depth + 1, sumDepth, count);
}

struct DerivedStats {
    double avgSearchDepth = 0.0;
    double avgTreeDepth = 0.0;
    long long totalWallTimeNs = 0;
    long long pureWallNs = 0; // Single-timer batch wall-clock (zero per-op Clock::now() overhead)
};

DerivedStats computeDerivedStats(const AutoFleetRegistry& reg) {
    DerivedStats d{};
    const TreeMetrics& m = reg.getTreeMetrics();
    const TimingMetrics& t = reg.getTimingMetrics();

    const long long searchOps = t.find.count + t.updateStatus.count;
    if (searchOps > 0) {
        d.avgSearchDepth = static_cast<double>(m.nodesVisitedSearch) / static_cast<double>(searchOps);
    }

    long long sumDepth = 0;
    long long count = 0;
    computeTreeDepthSums(reg.getTree().getRoot(), 1, sumDepth, count);
    if (count > 0) {
        d.avgTreeDepth = static_cast<double>(sumDepth) / static_cast<double>(count);
    }

    d.totalWallTimeNs = t.insert.totalNs + t.remove.totalNs + t.find.totalNs + t.updateStatus.totalNs;
    return d;
}

void serializeDeltaJson(double baseVal, double compareVal, std::ostringstream& oss) {
    if (baseVal == 0.0) {
        oss << "null";
        return;
    }
    const double pct = ((compareVal - baseVal) / baseVal) * 100.0;
    oss << std::fixed << std::setprecision(2) << pct;
}

void serializeEngineJson(const AutoFleetRegistry& reg,
                         const std::string& id,
                         const std::string& label,
                         const DerivedStats& d,
                         std::ostringstream& oss) {
    const TreeMetrics& m = reg.getTreeMetrics();
    const TimingMetrics& t = reg.getTimingMetrics();
    int serializedCount = 0;
    bool truncated = false;

    oss << "{"
        << "\"id\":" << jsonEscape(id) << ","
        << "\"label\":" << jsonEscape(label) << ","
        << "\"k\":" << reg.getK() << ","
        << "\"tree\":";
    serializeNodeJson(reg.getTree().getRoot(), 0, serializedCount, truncated, oss);
    oss << ",\"treeTruncated\":" << (truncated ? "true" : "false") << ","
        << "\"metrics\":{"
        << "\"nodeCount\":" << m.nodeCount << ","
        << "\"nodesVisitedSearch\":" << m.nodesVisitedSearch << ","
        << "\"nodesVisitedUpdate\":" << m.nodesVisitedUpdate << ","
        << "\"singleRotations\":" << m.singleRotations << ","
        << "\"balancingPointerChanges\":" << m.balancingPointerChanges << ","
        << "\"ordinaryPointerChanges\":" << m.ordinaryPointerChanges << ","
        << "\"heightUpdates\":" << m.heightUpdates << ","
        << "\"currentHeight\":" << m.currentHeight << ","
        << "\"maxObservedHeight\":" << m.maxObservedHeight
        << "},"
        << "\"timings\":{"
        << "\"INSERT\":";        serializeTimingJson(t.insert, oss);       oss << ","
        << "\"REMOVE\":";        serializeTimingJson(t.remove, oss);       oss << ","
        << "\"FIND\":";          serializeTimingJson(t.find, oss);         oss << ","
        << "\"UPDATE_STATUS\":"; serializeTimingJson(t.updateStatus, oss);
    oss << "},"
        << "\"derived\":{"
        << "\"avgSearchDepth\":" << std::fixed << std::setprecision(2) << d.avgSearchDepth << ","
        << "\"avgTreeDepth\":" << std::fixed << std::setprecision(2) << d.avgTreeDepth << ","
        << "\"totalWallTimeNs\":" << d.totalWallTimeNs << ","
        << "\"pureWallNs\":" << d.pureWallNs
        << "}"
        << "}";
}

std::string serializeStateJson(const ServerContext& ctx, long long pureWall1Ns = 0, long long pureWall2Ns = 0) {
    std::ostringstream oss;
    const TreeMetrics& m1 = ctx.registry1.getTreeMetrics();
    const TreeMetrics& m2 = ctx.registry2.getTreeMetrics();
    const TimingMetrics& t1 = ctx.registry1.getTimingMetrics();
    const TimingMetrics& t2 = ctx.registry2.getTimingMetrics();
    DerivedStats d1 = computeDerivedStats(ctx.registry1);
    DerivedStats d2 = computeDerivedStats(ctx.registry2);
    d1.pureWallNs = pureWall1Ns;
    d2.pureWallNs = pureWall2Ns;

    int serializedCount = 0;
    bool truncated = false;

    // Top-level fields mirror Engine 1 for full backward compatibility with Part A Single mode.
    oss << "{";
    oss << "\"k\":" << ctx.registry1.getK() << ",";
    oss << "\"k2\":" << ctx.registry2.getK() << ",";
    oss << "\"maxVisualHeight\":" << kMaxVisualDepth << ",";
    oss << "\"canUndo\":" << (ctx.commandHistory.empty() ? "false" : "true") << ",";
    oss << "\"historyCount\":" << ctx.commandHistory.size() << ",";
    oss << "\"tree\":";
    serializeNodeJson(ctx.registry1.getTree().getRoot(), 0, serializedCount, truncated, oss);
    oss << ",";
    oss << "\"treeTruncated\":" << (truncated ? "true" : "false") << ",";

    oss << "\"metrics\":{"
        << "\"nodeCount\":" << m1.nodeCount << ","
        << "\"nodesVisitedSearch\":" << m1.nodesVisitedSearch << ","
        << "\"nodesVisitedUpdate\":" << m1.nodesVisitedUpdate << ","
        << "\"singleRotations\":" << m1.singleRotations << ","
        << "\"balancingPointerChanges\":" << m1.balancingPointerChanges << ","
        << "\"ordinaryPointerChanges\":" << m1.ordinaryPointerChanges << ","
        << "\"heightUpdates\":" << m1.heightUpdates << ","
        << "\"currentHeight\":" << m1.currentHeight << ","
        << "\"maxObservedHeight\":" << m1.maxObservedHeight
        << "},";

    oss << "\"timings\":{";
    oss << "\"INSERT\":";        serializeTimingJson(t1.insert, oss);       oss << ",";
    oss << "\"REMOVE\":";        serializeTimingJson(t1.remove, oss);       oss << ",";
    oss << "\"FIND\":";          serializeTimingJson(t1.find, oss);         oss << ",";
    oss << "\"UPDATE_STATUS\":"; serializeTimingJson(t1.updateStatus, oss);
    oss << "},";

    // Part B Dual-Engine payloads + relative % deltas (Engine 2 vs Engine 1).
    oss << "\"engines\":[";
    serializeEngineJson(
        ctx.registry1,
        "engine1",
        "Engine 1 (k = " + std::to_string(ctx.registry1.getK()) + ")",
        d1,
        oss
    );
    oss << ",";
    serializeEngineJson(
        ctx.registry2,
        "engine2",
        "Engine 2 (k = " + std::to_string(ctx.registry2.getK()) + ")",
        d2,
        oss
    );
    oss << "],";

    oss << "\"comparison\":{"
        << "\"singleRotationsDeltaPct\":";        serializeDeltaJson(static_cast<double>(m1.singleRotations), static_cast<double>(m2.singleRotations), oss); oss << ","
        << "\"balancingPointerDeltaPct\":";       serializeDeltaJson(static_cast<double>(m1.balancingPointerChanges), static_cast<double>(m2.balancingPointerChanges), oss); oss << ","
        << "\"ordinaryPointerDeltaPct\":";        serializeDeltaJson(static_cast<double>(m1.ordinaryPointerChanges), static_cast<double>(m2.ordinaryPointerChanges), oss); oss << ","
        << "\"heightUpdatesDeltaPct\":";          serializeDeltaJson(static_cast<double>(m1.heightUpdates), static_cast<double>(m2.heightUpdates), oss); oss << ","
        << "\"nodesVisitedSearchDeltaPct\":";     serializeDeltaJson(static_cast<double>(m1.nodesVisitedSearch), static_cast<double>(m2.nodesVisitedSearch), oss); oss << ","
        << "\"nodesVisitedUpdateDeltaPct\":";     serializeDeltaJson(static_cast<double>(m1.nodesVisitedUpdate), static_cast<double>(m2.nodesVisitedUpdate), oss); oss << ","
        << "\"currentHeightDeltaPct\":";          serializeDeltaJson(static_cast<double>(m1.currentHeight > 0 ? m1.currentHeight : 0), static_cast<double>(m2.currentHeight > 0 ? m2.currentHeight : 0), oss); oss << ","
        << "\"maxObservedHeightDeltaPct\":";      serializeDeltaJson(static_cast<double>(m1.maxObservedHeight > 0 ? m1.maxObservedHeight : 0), static_cast<double>(m2.maxObservedHeight > 0 ? m2.maxObservedHeight : 0), oss); oss << ","
        << "\"avgSearchDepthDeltaPct\":";         serializeDeltaJson(d1.avgSearchDepth, d2.avgSearchDepth, oss); oss << ","
        << "\"avgTreeDepthDeltaPct\":";           serializeDeltaJson(d1.avgTreeDepth, d2.avgTreeDepth, oss); oss << ","
        << "\"totalWallTimeDeltaPct\":";          serializeDeltaJson(static_cast<double>(d1.totalWallTimeNs), static_cast<double>(d2.totalWallTimeNs), oss); oss << ","
        << "\"insertAvgDeltaPct\":";              serializeDeltaJson(t1.insert.avgNs(), t2.insert.avgNs(), oss); oss << ","
        << "\"removeAvgDeltaPct\":";              serializeDeltaJson(t1.remove.avgNs(), t2.remove.avgNs(), oss); oss << ","
        << "\"findAvgDeltaPct\":";                serializeDeltaJson(t1.find.avgNs(), t2.find.avgNs(), oss); oss << ","
        << "\"updateStatusAvgDeltaPct\":";        serializeDeltaJson(t1.updateStatus.avgNs(), t2.updateStatus.avgNs(), oss);
    oss << "},";

    oss << "\"lastResult\":";
    serializeOutcomeJson(ctx.lastOutcome, oss);
    oss << ",";

    oss << "\"batchSummary\":{"
        << "\"active\":" << (ctx.lastBatch.active ? "true" : "false") << ","
        << "\"executed\":" << ctx.lastBatch.executed << ","
        << "\"errors\":" << ctx.lastBatch.errors
        << "},";

    oss << "\"logs\":[";
    for (std::size_t i = 0; i < ctx.recentLogs.size(); ++i) {
        if (i > 0) {
            oss << ",";
        }
        serializeOutcomeJson(ctx.recentLogs[i], oss);
    }
    oss << "]";
    oss << "}";

    return oss.str();
}

// =============================================================================
// Batch Execution Helper
// =============================================================================

void executeBatchText(ServerContext& ctx, const std::string& text) {
    std::istringstream iss(text);
    std::string line;
    int executed = 0;
    int errors = 0;

    while (std::getline(iss, line)) {
        const std::string trimmed = trim(line);
        if (isCommentOrBlank(trimmed)) {
            continue;
        }
        CommandOutcome outcome = executeSingleCommand(ctx, trimmed);
        ++executed;
        if (!outcome.ok) {
            ++errors;
        } else {
            ctx.commandHistory.push_back(trimmed);
        }
        ctx.pushLog(outcome);
    }

    ctx.lastBatch = BatchSummary{true, executed, errors};
    if (executed == 0) {
        ctx.lastOutcome = CommandOutcome{true, "(batch)", "No executable commands found in batch.", false, 0};
    }
}

void undoLastCommand(ServerContext& ctx) {
    ctx.lastBatch = BatchSummary{};
    if (ctx.commandHistory.empty()) {
        ctx.lastOutcome = CommandOutcome{true, "UNDO", "Nothing to undo.", false, 0};
        return;
    }

    const std::string undone = ctx.commandHistory.back();
    ctx.commandHistory.pop_back();

    ctx.registry1.reset();
    ctx.registry2.reset();
    ctx.recentLogs.clear();

    for (const std::string& cmd : ctx.commandHistory) {
        CommandOutcome outcome = executeSingleCommand(ctx, cmd);
        ctx.pushLog(outcome);
    }

    bool hasHighlight = false;
    int highlightPlate = 0;
    if (!ctx.recentLogs.empty()) {
        hasHighlight = ctx.recentLogs.back().hasHighlightPlate;
        highlightPlate = ctx.recentLogs.back().highlightPlate;
    }
    ctx.lastOutcome = CommandOutcome{
        true,
        "UNDO",
        "Undid: " + undone,
        hasHighlight,
        highlightPlate
    };
}

// =============================================================================
// Minimal Cross-Platform HTTP/1.1 Server
// =============================================================================

struct HttpRequest {
    std::string method;
    std::string path;
    std::string body;
};

bool readHttpRequest(SocketHandle clientSock, HttpRequest& req) {
    std::string buffer;
    buffer.reserve(4096);
    char chunk[4096];

    std::size_t headerEnd = std::string::npos;
    while (headerEnd == std::string::npos) {
        const int bytes = recv(clientSock, chunk, sizeof(chunk), 0);
        if (bytes <= 0) {
            return false;
        }
        buffer.append(chunk, static_cast<std::size_t>(bytes));
        headerEnd = buffer.find("\r\n\r\n");
        if (buffer.size() > 65536 && headerEnd == std::string::npos) {
            return false;
        }
    }

    const std::string headerBlock = buffer.substr(0, headerEnd);
    std::istringstream headerStream(headerBlock);
    std::string requestLine;
    if (!std::getline(headerStream, requestLine)) {
        return false;
    }
    {
        std::istringstream rl(requestLine);
        std::string version;
        if (!(rl >> req.method >> req.path >> version)) {
            return false;
        }
    }

    // Strip query string if present
    const std::size_t qPos = req.path.find('?');
    if (qPos != std::string::npos) {
        req.path = req.path.substr(0, qPos);
    }

    std::size_t contentLength = 0;
    std::string headerLine;
    while (std::getline(headerStream, headerLine)) {
        const std::size_t colon = headerLine.find(':');
        if (colon != std::string::npos) {
            const std::string key = toUpper(trim(headerLine.substr(0, colon)));
            const std::string val = trim(headerLine.substr(colon + 1));
            if (key == "CONTENT-LENGTH") {
                try {
                    contentLength = static_cast<std::size_t>(std::stoull(val));
                } catch (...) {
                    contentLength = 0;
                }
            }
        }
    }

    const std::size_t bodyStart = headerEnd + 4;
    req.body = buffer.substr(bodyStart);
    if (contentLength > req.body.size()) {
        req.body.reserve(contentLength);
    }

    while (req.body.size() < contentLength) {
        const int bytes = recv(clientSock, chunk, sizeof(chunk), 0);
        if (bytes <= 0) {
            break;
        }
        req.body.append(chunk, static_cast<std::size_t>(bytes));
    }
    if (req.body.size() > contentLength) {
        req.body.resize(contentLength);
    }

    return true;
}

bool sendAll(SocketHandle sock, const std::string& data) {
    std::size_t totalSent = 0;
    while (totalSent < data.size()) {
        const int sent = send(
            sock,
            data.data() + totalSent,
            static_cast<int>(data.size() - totalSent),
            0
        );
        if (sent <= 0) {
            return false;
        }
        totalSent += static_cast<std::size_t>(sent);
    }
    return true;
}

void sendHttpResponse(SocketHandle clientSock,
                      int statusCode,
                      const std::string& statusText,
                      const std::string& contentType,
                      const std::string& body) {
    std::ostringstream resp;
    resp << "HTTP/1.1 " << statusCode << " " << statusText << "\r\n"
         << "Content-Type: " << contentType << "\r\n"
         << "Content-Length: " << body.size() << "\r\n"
         << "Access-Control-Allow-Origin: *\r\n"
         << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
         << "Access-Control-Allow-Headers: Content-Type\r\n"
         << "Cache-Control: no-store\r\n"
         << "Connection: close\r\n"
         << "\r\n"
         << body;
    sendAll(clientSock, resp.str());
}

bool readFileContents(const std::string& path, std::string& out) {
    std::ifstream ifs(path, std::ios::in | std::ios::binary);
    if (!ifs.is_open()) {
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    out = oss.str();
    return true;
}

bool loadDashboardHtml(const std::string& explicitWebPath, std::string& htmlOut) {
    if (!explicitWebPath.empty()) {
        return readFileContents(explicitWebPath, htmlOut);
    }
    const std::vector<std::string> candidates = {
        "dashboard.html",
        "../dashboard.html",
        "../../dashboard.html"
    };
    for (const std::string& path : candidates) {
        if (readFileContents(path, htmlOut)) {
            return true;
        }
    }
    return false;
}

int runHttpServer(int port, int k1, int k2, const std::string& webPath) {
#ifdef _WIN32
    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "Failed to initialize Winsock2.\n";
        return 1;
    }
#endif

    SocketHandle serverSock = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSock == INVALID_SOCK) {
        std::cerr << "Failed to create server socket.\n";
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    int opt = 1;
#ifdef _WIN32
    setsockopt(serverSock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));
#else
    setsockopt(serverSock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#endif

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(serverSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::cerr << "Failed to bind to 127.0.0.1:" << port << " (port may be in use).\n";
        closeSocket(serverSock);
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    if (listen(serverSock, 16) != 0) {
        std::cerr << "Failed to listen on socket.\n";
        closeSocket(serverSock);
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    ServerContext ctx(k1, k2);

    std::cout << "===================================================================\n"
              << "  AutoFleet AVL & k-AVL Backend Server (Engine 1: k=" << k1
              << " | Engine 2: k=" << k2 << ")\n"
              << "  Dashboard URL: http://127.0.0.1:" << port << "/\n"
              << "  Press Ctrl+C to stop.\n"
              << "===================================================================\n"
              << std::flush;

    while (true) {
        SocketHandle clientSock = accept(serverSock, nullptr, nullptr);
        if (clientSock == INVALID_SOCK) {
            continue;
        }

        HttpRequest req;
        if (readHttpRequest(clientSock, req)) {
            if (req.method == "OPTIONS") {
                sendHttpResponse(clientSock, 204, "No Content", "text/plain", "");
            } else if (req.method == "GET" && (req.path == "/" || req.path == "/dashboard.html")) {
                std::string html;
                if (loadDashboardHtml(webPath, html)) {
                    sendHttpResponse(clientSock, 200, "OK", "text/html; charset=utf-8", html);
                } else {
                    sendHttpResponse(
                        clientSock,
                        404,
                        "Not Found",
                        "text/plain; charset=utf-8",
                        "dashboard.html not found. Start from the project root or pass --web <path>."
                    );
                }
            } else if (req.method == "GET" && req.path == "/api/state") {
                sendHttpResponse(clientSock, 200, "OK", "application/json; charset=utf-8", serializeStateJson(ctx));
            } else if (req.method == "POST" && req.path == "/api/command") {
                ctx.lastBatch = BatchSummary{};
                const std::string trimmed = trim(req.body);
                CommandOutcome outcome = executeSingleCommand(ctx, trimmed);
                if (!isCommentOrBlank(trimmed)) {
                    if (outcome.ok) {
                        ctx.commandHistory.push_back(trimmed);
                    }
                    ctx.pushLog(outcome);
                } else {
                    ctx.lastOutcome = outcome;
                }
                sendHttpResponse(clientSock, 200, "OK", "application/json; charset=utf-8", serializeStateJson(ctx));
            } else if (req.method == "POST" && req.path == "/api/batch") {
                executeBatchText(ctx, req.body);
                sendHttpResponse(clientSock, 200, "OK", "application/json; charset=utf-8", serializeStateJson(ctx));
            } else if (req.method == "POST" && req.path == "/api/undo") {
                undoLastCommand(ctx);
                sendHttpResponse(clientSock, 200, "OK", "application/json; charset=utf-8", serializeStateJson(ctx));
            } else if (req.method == "POST" && req.path == "/api/reset") {
                ctx.registry1.reset();
                ctx.registry2.reset();
                ctx.commandHistory.clear();
                ctx.recentLogs.clear();
                ctx.lastBatch = BatchSummary{};
                ctx.lastOutcome = CommandOutcome{true, "RESET", "RESET complete. Both trees cleared and all metrics zeroed.", false, 0};
                sendHttpResponse(clientSock, 200, "OK", "application/json; charset=utf-8", serializeStateJson(ctx));
            } else {
                sendHttpResponse(clientSock, 404, "Not Found", "application/json; charset=utf-8", "{\"error\":\"Not found\"}");
            }
        }

        closeSocket(clientSock);
    }

    closeSocket(serverSock);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}

int runCliMode(const std::string& inputFile, const std::string& outputFile, int k1, int k2) {
    std::string content;
    if (inputFile == "-") {
        std::ostringstream oss;
        oss << std::cin.rdbuf();
        content = oss.str();
    } else if (!readFileContents(inputFile, content)) {
        std::cerr << "Error: Could not open command file: " << inputFile << "\n";
        return 1;
    }

    ServerContext ctx(k1, k2);
    executeBatchText(ctx, content);
    const std::string json = serializeStateJson(ctx);

    if (outputFile.empty()) {
        std::cout << json << "\n";
    } else {
        std::ofstream ofs(outputFile, std::ios::out | std::ios::binary);
        if (!ofs.is_open()) {
            std::cerr << "Error: Could not write JSON output file: " << outputFile << "\n";
            return 1;
        }
        ofs << json << "\n";
        std::cout << "Executed " << ctx.lastBatch.executed << " command(s) ("
                  << ctx.lastBatch.errors << " error(s)). Exported JSON state to: "
                  << outputFile << "\n";
    }
    return 0;
}

enum class ParsedOp { INSERT, REMOVE, FIND, UPDATE_STATUS, RESET };

struct ParsedCommand {
    ParsedOp op;
    int plate = 0;
    VehicleStatus status = VehicleStatus::IDLE;
};

int runBenchMode(const std::string& inputFile, const std::string& outputFile, int k1, int k2) {
    std::string content;
    if (inputFile == "-") {
        std::ostringstream oss;
        oss << std::cin.rdbuf();
        content = oss.str();
    } else if (!readFileContents(inputFile, content)) {
        std::cerr << "Error: Could not open command file: " << inputFile << "\n";
        return 1;
    }

    std::vector<ParsedCommand> cmds;
    cmds.reserve(65536);
    std::istringstream iss(content);
    std::string line;
    int parseErrors = 0;
    while (std::getline(iss, line)) {
        const std::string trimmed = trim(line);
        if (isCommentOrBlank(trimmed)) continue;
        std::istringstream ls(trimmed);
        std::string opTok;
        ls >> opTok;
        const std::string op = toUpper(opTok);
        if (op == "INSERT" || op == "UPDATE_STATUS") {
            std::string pTok, sTok;
            int plate = 0;
            VehicleStatus st = VehicleStatus::IDLE;
            if ((ls >> pTok >> sTok) && parseIntStrict(pTok, plate) && parseStatus(sTok, st)) {
                cmds.push_back(ParsedCommand{op == "INSERT" ? ParsedOp::INSERT : ParsedOp::UPDATE_STATUS, plate, st});
            } else {
                ++parseErrors;
            }
        } else if (op == "REMOVE" || op == "FIND") {
            std::string pTok;
            int plate = 0;
            if ((ls >> pTok) && parseIntStrict(pTok, plate)) {
                cmds.push_back(ParsedCommand{op == "REMOVE" ? ParsedOp::REMOVE : ParsedOp::FIND, plate, VehicleStatus::IDLE});
            } else {
                ++parseErrors;
            }
        } else if (op == "RESET") {
            cmds.push_back(ParsedCommand{ParsedOp::RESET, 0, VehicleStatus::IDLE});
        } else {
            ++parseErrors;
        }
    }

    auto runRegistry = [&](AutoFleetRegistry& reg) {
        volatile int sink = 0;
        for (const ParsedCommand& c : cmds) {
            switch (c.op) {
                case ParsedOp::INSERT:        reg.insert(c.plate, c.status); break;
                case ParsedOp::REMOVE:        sink += reg.remove(c.plate) ? 1 : 0; break;
                case ParsedOp::FIND:          sink += reg.find(c.plate).found ? 1 : 0; break;
                case ParsedOp::UPDATE_STATUS: sink += reg.updateStatus(c.plate, c.status) ? 1 : 0; break;
                case ParsedOp::RESET:         reg.reset(); break;
            }
        }
        (void)sink;
    };

    auto measurePureWall = [&](int kVal) -> long long {
        KAVLTree tree(kVal);
        volatile int sink = 0;
        const auto start = std::chrono::high_resolution_clock::now();
        for (const ParsedCommand& c : cmds) {
            switch (c.op) {
                case ParsedOp::INSERT:        tree.insert(c.plate, c.status); break;
                case ParsedOp::REMOVE:        sink += tree.remove(c.plate) ? 1 : 0; break;
                case ParsedOp::FIND:          sink += tree.find(c.plate).found ? 1 : 0; break;
                case ParsedOp::UPDATE_STATUS: sink += tree.updateStatus(c.plate, c.status) ? 1 : 0; break;
                case ParsedOp::RESET:         tree.reset(); break;
            }
        }
        const auto end = std::chrono::high_resolution_clock::now();
        (void)sink;
        return std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    };

    // Measure pure wall-clock time cleanly (non-interleaved, no per-op Clock::now() overhead)
    const long long pureWall1 = measurePureWall(k1);
    const long long pureWall2 = measurePureWall(k2);

    // Measure full instrumented per-op timings & structural metrics (non-interleaved)
    ServerContext ctx(k1, k2);
    runRegistry(ctx.registry1);
    runRegistry(ctx.registry2);
    ctx.lastBatch = BatchSummary{true, static_cast<int>(cmds.size()), parseErrors};
    ctx.lastOutcome = CommandOutcome{true, "(bench)", "Benchmark complete.", false, 0};

    const std::string json = serializeStateJson(ctx, pureWall1, pureWall2);
    if (outputFile.empty()) {
        std::cout << json << "\n";
    } else {
        std::ofstream ofs(outputFile, std::ios::out | std::ios::binary);
        if (!ofs.is_open()) {
            std::cerr << "Error: Could not write JSON output file: " << outputFile << "\n";
            return 1;
        }
        ofs << json << "\n";
    }
    return 0;
}

void printUsage(const char* prog) {
    std::cout << "AutoFleet AVL & k-AVL Registry Backend\n"
              << "Usage:\n"
              << "  " << prog << " [--port 8080] [--k 1] [--k2 4] [--web dashboard.html]\n"
              << "  " << prog << " --cli <commands.txt|-> [--out state.json] [--k 1] [--k2 4]\n"
              << "  " << prog << " --bench <commands.txt|-> [--out state.json] [--k 1] [--k2 4]\n";
}

} // namespace

int main(int argc, char* argv[]) {
    int port = 8080;
    int k1 = 1;
    int k2 = 4;
    bool cliMode = false;
    bool benchMode = false;
    std::string cliFile;
    std::string outFile;
    std::string webPath;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "--port" && i + 1 < argc) {
            if (!parseIntStrict(argv[++i], port) || port <= 0 || port > 65535) {
                std::cerr << "Invalid port number.\n";
                return 1;
            }
        } else if (arg == "--k" && i + 1 < argc) {
            if (!parseIntStrict(argv[++i], k1) || k1 < 1) {
                std::cerr << "Invalid k value (must be >= 1).\n";
                return 1;
            }
        } else if (arg == "--k2" && i + 1 < argc) {
            if (!parseIntStrict(argv[++i], k2) || k2 < 1) {
                std::cerr << "Invalid k2 value (must be >= 1).\n";
                return 1;
            }
        } else if (arg == "--web" && i + 1 < argc) {
            webPath = argv[++i];
        } else if (arg == "--cli" && i + 1 < argc) {
            cliMode = true;
            cliFile = argv[++i];
        } else if (arg == "--bench" && i + 1 < argc) {
            benchMode = true;
            cliFile = argv[++i];
        } else if (arg == "--out" && i + 1 < argc) {
            outFile = argv[++i];
        } else {
            std::cerr << "Unknown or incomplete argument: " << arg << "\n";
            printUsage(argv[0]);
            return 1;
        }
    }

    if (benchMode) {
        return runBenchMode(cliFile, outFile, k1, k2);
    }

    if (cliMode) {
        return runCliMode(cliFile, outFile, k1, k2);
    }

    return runHttpServer(port, k1, k2, webPath);
}