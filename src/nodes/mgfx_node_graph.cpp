#include <charconv>
#include "mgfx_node_graph.h"

#include <algorithm>
#include <iomanip>
#include <map>
#include <queue>
#include <sstream>
#include <stdexcept>

// Simple JSON implementation for serialization
// Using a minimal approach to avoid external dependencies

namespace mgfx::nodes {

// ─────────────────────────────────────────────────────────────────────────────
// Node Implementation
// ─────────────────────────────────────────────────────────────────────────────

Node::Node() = default;
Node::~Node() = default;

Node::Node(Node&&) noexcept = default;
Node& Node::operator=(Node&&) noexcept = default;

SlotIndex Node::addInput(const std::string& name, const std::string& dataType,
                         uint32_t color) {
    mInputs.emplace_back(name, dataType, color);
    return static_cast<SlotIndex>(mInputs.size() - 1);
}

SlotIndex Node::addOutput(const std::string& name, const std::string& dataType,
                          uint32_t color) {
    mOutputs.emplace_back(name, dataType, color);
    mOutputData.emplace_back();  // Add corresponding data slot
    return static_cast<SlotIndex>(mOutputs.size() - 1);
}

void Node::removeInput(SlotIndex idx) {
    if (idx >= 0 && idx < static_cast<SlotIndex>(mInputs.size())) {
        mInputs.erase(mInputs.begin() + idx);
    }
}

void Node::removeOutput(SlotIndex idx) {
    if (idx >= 0 && idx < static_cast<SlotIndex>(mOutputs.size())) {
        mOutputs.erase(mOutputs.begin() + idx);
        mOutputData.erase(mOutputData.begin() + idx);
    }
}

void Node::getInputSlotPosition(SlotIndex idx, float& x, float& y) const {
    constexpr float kMaxSlotSpacing = 20.0f;
    constexpr float kEdgePadding = 4.0f;
    const int count = static_cast<int>(mInputs.size());
    const float usableH = mHeight - kEdgePadding * 2.0f;
    const float spacing = (count > 1) ? std::min(kMaxSlotSpacing, usableH / static_cast<float>(count - 1)) : 0.0f;
    const float totalH = (count > 1) ? spacing * static_cast<float>(count - 1) : 0.0f;
    const float startY = (mHeight - totalH) * 0.5f;

    x = 0;
    y = startY + idx * spacing;
}

void Node::getOutputSlotPosition(SlotIndex idx, float& x, float& y) const {
    constexpr float kMaxSlotSpacing = 20.0f;
    constexpr float kEdgePadding = 4.0f;
    const int count = static_cast<int>(mOutputs.size());
    const float usableH = mHeight - kEdgePadding * 2.0f;
    const float spacing = (count > 1) ? std::min(kMaxSlotSpacing, usableH / static_cast<float>(count - 1)) : 0.0f;
    const float totalH = (count > 1) ? spacing * static_cast<float>(count - 1) : 0.0f;
    const float startY = (mHeight - totalH) * 0.5f;

    x = mWidth;
    y = startY + idx * spacing;
}

std::any Node::getInputData(SlotIndex slot) const {
    if (slot < 0 || slot >= static_cast<SlotIndex>(mInputs.size())) {
        return {};
    }

    const Slot& inputSlot = mInputs[slot];
    if (inputSlot.link == kInvalidLinkId || !mGraph) {
        return {};
    }

    // Follow the link to get source data
    const Link* link = mGraph->getLink(inputSlot.link);
    if (!link) {
        return {};
    }

    const Node* srcNode = mGraph->getNode(link->srcNode);
    if (!srcNode) {
        return {};
    }

    return srcNode->getOutputData(link->srcSlot);
}

void Node::setOutputData(SlotIndex slot, std::any data) {
    if (slot >= 0 && slot < static_cast<SlotIndex>(mOutputData.size())) {
        mOutputData[slot] = std::move(data);
    }
}

std::any Node::getOutputData(SlotIndex slot) const {
    if (slot >= 0 && slot < static_cast<SlotIndex>(mOutputData.size())) {
        return mOutputData[slot];
    }
    return {};
}

// ─────────────────────────────────────────────────────────────────────────────
// NodeGraph Implementation
// ─────────────────────────────────────────────────────────────────────────────

NodeGraph::NodeGraph() = default;
NodeGraph::~NodeGraph() = default;

NodeGraph::NodeGraph(NodeGraph&&) noexcept = default;
NodeGraph& NodeGraph::operator=(NodeGraph&&) noexcept = default;

NodeId NodeGraph::addNode(std::unique_ptr<Node> node) {
    NodeId id = mNextNodeId++;
    node->setId(id);
    node->setGraph(this);
    mNodes.push_back(std::move(node));
    notifyChange();
    return id;
}

void NodeGraph::removeNode(NodeId id) {
    // First, remove all links connected to this node
    auto linkIt = mLinks.begin();
    while (linkIt != mLinks.end()) {
        if (linkIt->srcNode == id || linkIt->dstNode == id) {
            // Clear slot references before removing
            if (linkIt->srcNode != id) {
                Node* srcNode = getNode(linkIt->srcNode);
                if (srcNode && linkIt->srcSlot < static_cast<SlotIndex>(srcNode->outputCount())) {
                    auto& links = srcNode->output(linkIt->srcSlot).links;
                    links.erase(std::remove(links.begin(), links.end(), linkIt->id), links.end());
                }
            }
            if (linkIt->dstNode != id) {
                Node* dstNode = getNode(linkIt->dstNode);
                if (dstNode && linkIt->dstSlot < static_cast<SlotIndex>(dstNode->inputCount())) {
                    dstNode->input(linkIt->dstSlot).link = kInvalidLinkId;
                }
            }
            linkIt = mLinks.erase(linkIt);
        } else {
            ++linkIt;
        }
    }

    // Remove the node
    auto nodeIt = std::find_if(mNodes.begin(), mNodes.end(),
        [id](const auto& node) { return node->id() == id; });
    if (nodeIt != mNodes.end()) {
        mNodes.erase(nodeIt);
    }

    notifyChange();
}

Node* NodeGraph::getNode(NodeId id) {
    for (auto& node : mNodes) {
        if (node->id() == id) {
            return node.get();
        }
    }
    return nullptr;
}

const Node* NodeGraph::getNode(NodeId id) const {
    for (const auto& node : mNodes) {
        if (node->id() == id) {
            return node.get();
        }
    }
    return nullptr;
}

Node* NodeGraph::nodeAtPosition(float x, float y) {
    // Search in reverse order (top-most first, assuming later nodes are on top)
    for (auto it = mNodes.rbegin(); it != mNodes.rend(); ++it) {
        Node* node = it->get();
        if (x >= node->x() && x <= node->x() + node->width() &&
            y >= node->y() && y <= node->y() + node->height()) {
            return node;
        }
    }
    return nullptr;
}

LinkId NodeGraph::connect(NodeId srcNode, SlotIndex srcSlot,
                          NodeId dstNode, SlotIndex dstSlot) {
    if (!canConnect(srcNode, srcSlot, dstNode, dstSlot)) {
        return kInvalidLinkId;
    }

    Node* src = getNode(srcNode);
    Node* dst = getNode(dstNode);
    if (!src || !dst) {
        return kInvalidLinkId;
    }

    // Disconnect any existing link to this input
    if (dst->input(dstSlot).link != kInvalidLinkId) {
        disconnect(dst->input(dstSlot).link);
    }

    // Create the link
    LinkId id = mNextLinkId++;
    Link link(id, srcNode, srcSlot, dstNode, dstSlot);

    // Inherit color from source slot
    link.color = src->output(srcSlot).color;

    mLinks.push_back(link);

    // Update slot references
    src->output(srcSlot).links.push_back(id);
    dst->input(dstSlot).link = id;

    notifyChange();
    return id;
}

void NodeGraph::disconnect(LinkId id) {
    auto it = std::find_if(mLinks.begin(), mLinks.end(),
        [id](const Link& link) { return link.id == id; });

    if (it == mLinks.end()) {
        return;
    }

    // Clear slot references
    Node* srcNode = getNode(it->srcNode);
    Node* dstNode = getNode(it->dstNode);

    if (srcNode && it->srcSlot < static_cast<SlotIndex>(srcNode->outputCount())) {
        auto& links = srcNode->output(it->srcSlot).links;
        links.erase(std::remove(links.begin(), links.end(), id), links.end());
    }

    if (dstNode && it->dstSlot < static_cast<SlotIndex>(dstNode->inputCount())) {
        dstNode->input(it->dstSlot).link = kInvalidLinkId;
    }

    mLinks.erase(it);
    notifyChange();
}

void NodeGraph::disconnectSlot(NodeId nodeId, SlotType slotType, SlotIndex slotIdx) {
    std::vector<LinkId> toDisconnect;

    for (const auto& link : mLinks) {
        if (slotType == SlotType::Output) {
            if (link.srcNode == nodeId && link.srcSlot == slotIdx) {
                toDisconnect.push_back(link.id);
            }
        } else {
            if (link.dstNode == nodeId && link.dstSlot == slotIdx) {
                toDisconnect.push_back(link.id);
            }
        }
    }

    for (LinkId id : toDisconnect) {
        disconnect(id);
    }
}

Link* NodeGraph::getLink(LinkId id) {
    for (auto& link : mLinks) {
        if (link.id == id) {
            return &link;
        }
    }
    return nullptr;
}

const Link* NodeGraph::getLink(LinkId id) const {
    for (const auto& link : mLinks) {
        if (link.id == id) {
            return &link;
        }
    }
    return nullptr;
}

bool NodeGraph::canConnect(NodeId srcNodeId, SlotIndex srcSlot,
                           NodeId dstNodeId, SlotIndex dstSlot) const {
    // Can't connect a node to itself
    if (srcNodeId == dstNodeId) {
        return false;
    }

    const Node* srcNode = getNode(srcNodeId);
    const Node* dstNode = getNode(dstNodeId);

    if (!srcNode || !dstNode) {
        return false;
    }

    if (srcSlot < 0 || srcSlot >= static_cast<SlotIndex>(srcNode->outputCount())) {
        return false;
    }

    if (dstSlot < 0 || dstSlot >= static_cast<SlotIndex>(dstNode->inputCount())) {
        return false;
    }

    // Check type compatibility
    const std::string& srcType = srcNode->output(srcSlot).dataType;
    const std::string& dstType = dstNode->input(dstSlot).dataType;

    // "*" matches any type
    if (srcType == "*" || dstType == "*") {
        return true;
    }

    return srcType == dstType;
}

void NodeGraph::execute() {
    // Build adjacency list and in-degree count
    std::map<NodeId, std::vector<NodeId>> adj;
    std::map<NodeId, int> inDegree;

    for (const auto& node : mNodes) {
        inDegree[node->id()] = 0;
    }

    for (const auto& link : mLinks) {
        adj[link.srcNode].push_back(link.dstNode);
        inDegree[link.dstNode]++;
    }

    // Kahn's algorithm for topological sort
    std::queue<NodeId> queue;
    for (const auto& [id, degree] : inDegree) {
        if (degree == 0) {
            queue.push(id);
        }
    }

    std::vector<NodeId> order;
    while (!queue.empty()) {
        NodeId current = queue.front();
        queue.pop();
        order.push_back(current);

        for (NodeId neighbor : adj[current]) {
            if (--inDegree[neighbor] == 0) {
                queue.push(neighbor);
            }
        }
    }

    // Execute nodes in topological order
    for (NodeId id : order) {
        if (Node* node = getNode(id)) {
            node->onExecute();
        }
    }
}

void NodeGraph::clear() {
    mNodes.clear();
    mLinks.clear();
    notifyChange();
}

// ─────────────────────────────────────────────────────────────────────────────
// Serialization - Simple JSON Implementation
// ─────────────────────────────────────────────────────────────────────────────

namespace {

std::string escapeJson(const std::string& s) {
    std::ostringstream o;
    for (char c : s) {
        switch (c) {
            case '"': o << "\\\""; break;
            case '\\': o << "\\\\"; break;
            case '\b': o << "\\b"; break;
            case '\f': o << "\\f"; break;
            case '\n': o << "\\n"; break;
            case '\r': o << "\\r"; break;
            case '\t': o << "\\t"; break;
            default:
                if ('\x00' <= c && c <= '\x1f') {
                    o << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c);
                } else {
                    o << c;
                }
        }
    }
    return o.str();
}

} // anonymous namespace

std::string NodeGraph::serialize() const {
    std::ostringstream json;
    json << "{\n";

    // Serialize nodes
    json << "  \"nodes\": [\n";
    for (size_t i = 0; i < mNodes.size(); ++i) {
        const Node& node = *mNodes[i];
        json << "    {\n";
        json << "      \"id\": " << node.id() << ",\n";
        json << "      \"type\": \"" << escapeJson(node.type()) << "\",\n";
        json << "      \"title\": \"" << escapeJson(node.title()) << "\",\n";
        json << "      \"x\": " << node.x() << ",\n";
        json << "      \"y\": " << node.y() << ",\n";
        json << "      \"width\": " << node.width() << ",\n";
        json << "      \"height\": " << node.height() << ",\n";
        json << "      \"bgColor\": " << node.bgColor() << ",\n";
        json << "      \"titleBgColor\": " << node.titleBgColor() << ",\n";
        json << "      \"collapsed\": " << (node.isCollapsed() ? "true" : "false") << ",\n";

        if (auto state = node.saveState()) {
            json << "      \"state\": \"" << escapeJson(*state) << "\",\n";
        }

        // Inputs
        json << "      \"inputs\": [\n";
        for (size_t j = 0; j < node.inputCount(); ++j) {
            const Slot& slot = node.input(static_cast<SlotIndex>(j));
            json << "        {\"name\": \"" << escapeJson(slot.name) << "\", ";
            json << "\"dataType\": \"" << escapeJson(slot.dataType) << "\", ";
            json << "\"color\": " << slot.color << "}";
            if (j + 1 < node.inputCount()) json << ",";
            json << "\n";
        }
        json << "      ],\n";

        // Outputs
        json << "      \"outputs\": [\n";
        for (size_t j = 0; j < node.outputCount(); ++j) {
            const Slot& slot = node.output(static_cast<SlotIndex>(j));
            json << "        {\"name\": \"" << escapeJson(slot.name) << "\", ";
            json << "\"dataType\": \"" << escapeJson(slot.dataType) << "\", ";
            json << "\"color\": " << slot.color << "}";
            if (j + 1 < node.outputCount()) json << ",";
            json << "\n";
        }
        json << "      ]\n";

        json << "    }";
        if (i + 1 < mNodes.size()) json << ",";
        json << "\n";
    }
    json << "  ],\n";

    // Serialize links
    json << "  \"links\": [\n";
    for (size_t i = 0; i < mLinks.size(); ++i) {
        const Link& link = mLinks[i];
        json << "    {";
        json << "\"id\": " << link.id << ", ";
        json << "\"srcNode\": " << link.srcNode << ", ";
        json << "\"srcSlot\": " << link.srcSlot << ", ";
        json << "\"dstNode\": " << link.dstNode << ", ";
        json << "\"dstSlot\": " << link.dstSlot << ", ";
        json << "\"color\": " << link.color;
        json << "}";
        if (i + 1 < mLinks.size()) json << ",";
        json << "\n";
    }
    json << "  ]\n";

    json << "}\n";
    return json.str();
}

bool NodeGraph::deserialize(const std::string& jsonStr,
                            std::function<std::unique_ptr<Node>(const std::string& type)> nodeFactory) {
    // Simple JSON parser - this is a minimal implementation
    // For production use, consider using a proper JSON library

    clear();

    // This is a simplified parser - it expects well-formed JSON
    // A proper implementation would use a full JSON parser

    size_t pos = 0;
    auto skipWhitespace = [&]() {
        while (pos < jsonStr.size() && std::isspace(jsonStr[pos])) pos++;
    };

    auto expectChar = [&](char c) -> bool {
        skipWhitespace();
        if (pos < jsonStr.size() && jsonStr[pos] == c) {
            pos++;
            return true;
        }
        return false;
    };

    auto parseString = [&]() -> std::string {
        skipWhitespace();
        if (pos >= jsonStr.size() || jsonStr[pos] != '"') return "";
        pos++;  // skip opening quote
        std::string result;
        while (pos < jsonStr.size() && jsonStr[pos] != '"') {
            if (jsonStr[pos] == '\\' && pos + 1 < jsonStr.size()) {
                pos++;
                switch (jsonStr[pos]) {
                    case 'u': {
                        // escapeJson emits \u00xx for otherwise unescaped control bytes.
                        if (jsonStr.compare(pos + 1, 2, "00") == 0 && pos + 4 < jsonStr.size()) {
                            unsigned byte = 0;
                            auto first = jsonStr.data() + pos + 3;
                            if (std::from_chars(first, first + 2, byte, 16).ptr == first + 2 &&
                                byte < 0x20) {
                                result += static_cast<char>(byte);
                                pos += 4;
                                break;
                            }
                        }
                        result += 'u';
                        break;
                    }
                    case 'b': result += '\b'; break;
                    case 'f': result += '\f'; break;
                    case 'n': result += '\n'; break;
                    case 't': result += '\t'; break;
                    case 'r': result += '\r'; break;
                    case '\\': result += '\\'; break;
                    case '"': result += '"'; break;
                    default: result += jsonStr[pos];
                }
            } else {
                result += jsonStr[pos];
            }
            pos++;
        }
        if (pos < jsonStr.size()) pos++;  // skip closing quote
        return result;
    };

    auto parseNumber = [&]() -> double {
        skipWhitespace();
        size_t start = pos;
        if (pos < jsonStr.size() && jsonStr[pos] == '-') pos++;
        while (pos < jsonStr.size() && (std::isdigit(jsonStr[pos]) || jsonStr[pos] == '.')) pos++;
        return std::stod(jsonStr.substr(start, pos - start));
    };

    auto parseBool = [&]() -> bool {
        skipWhitespace();
        if (jsonStr.substr(pos, 4) == "true") { pos += 4; return true; }
        if (jsonStr.substr(pos, 5) == "false") { pos += 5; return false; }
        return false;
    };

    // Parse the JSON structure
    if (!expectChar('{')) return false;

    std::map<NodeId, NodeId> oldToNewId;
    NodeId maxNodeId = 0;
    LinkId maxLinkId = 0;

    while (pos < jsonStr.size()) {
        skipWhitespace();
        if (jsonStr[pos] == '}') break;

        std::string key = parseString();
        if (!expectChar(':')) return false;

        if (key == "nodes") {
            if (!expectChar('[')) return false;
            while (pos < jsonStr.size()) {
                skipWhitespace();
                if (jsonStr[pos] == ']') { pos++; break; }
                if (jsonStr[pos] == ',') { pos++; continue; }

                if (!expectChar('{')) return false;

                NodeId oldId = kInvalidNodeId;
                std::string type, title;
                std::optional<std::string> state;
                float x = 0, y = 0, width = 140, height = 80;
                uint32_t bgColor = 0xFF353535, titleBgColor = 0xFF454545;
                bool collapsed = false;
                std::vector<Slot> inputs, outputs;

                while (pos < jsonStr.size()) {
                    skipWhitespace();
                    if (jsonStr[pos] == '}') { pos++; break; }
                    if (jsonStr[pos] == ',') { pos++; continue; }

                    std::string propKey = parseString();
                    if (!expectChar(':')) return false;

                    if (propKey == "id") oldId = static_cast<NodeId>(parseNumber());
                    else if (propKey == "type") type = parseString();
                    else if (propKey == "state") state = parseString();
                    else if (propKey == "title") title = parseString();
                    else if (propKey == "x") x = static_cast<float>(parseNumber());
                    else if (propKey == "y") y = static_cast<float>(parseNumber());
                    else if (propKey == "width") width = static_cast<float>(parseNumber());
                    else if (propKey == "height") height = static_cast<float>(parseNumber());
                    else if (propKey == "bgColor") bgColor = static_cast<uint32_t>(parseNumber());
                    else if (propKey == "titleBgColor") titleBgColor = static_cast<uint32_t>(parseNumber());
                    else if (propKey == "collapsed") collapsed = parseBool();
                    else if (propKey == "inputs" || propKey == "outputs") {
                        auto& slots = (propKey == "inputs") ? inputs : outputs;
                        if (!expectChar('[')) return false;
                        while (pos < jsonStr.size()) {
                            skipWhitespace();
                            if (jsonStr[pos] == ']') { pos++; break; }
                            if (jsonStr[pos] == ',') { pos++; continue; }
                            if (!expectChar('{')) return false;

                            Slot slot;
                            while (pos < jsonStr.size()) {
                                skipWhitespace();
                                if (jsonStr[pos] == '}') { pos++; break; }
                                if (jsonStr[pos] == ',') { pos++; continue; }
                                std::string slotKey = parseString();
                                if (!expectChar(':')) return false;
                                if (slotKey == "name") slot.name = parseString();
                                else if (slotKey == "dataType") slot.dataType = parseString();
                                else if (slotKey == "color") slot.color = static_cast<uint32_t>(parseNumber());
                            }
                            slots.push_back(std::move(slot));
                        }
                    }
                }

                // Create node using factory
                auto node = nodeFactory(type);
                if (node) {
                    node->setType(type);
                    node->setTitle(title);
                    node->setPosition(x, y);
                    node->setSize(width, height);
                    node->setBgColor(bgColor);
                    node->setTitleBgColor(titleBgColor);
                    node->setCollapsed(collapsed);

                    // Add slots if factory didn't create them
                    if (node->inputCount() == 0) {
                        for (const auto& slot : inputs) {
                            node->addInput(slot.name, slot.dataType, slot.color);
                        }
                    }
                    if (node->outputCount() == 0) {
                        for (const auto& slot : outputs) {
                            node->addOutput(slot.name, slot.dataType, slot.color);
                        }
                    }

                    if (state && !node->loadState(*state)) return false;
                    NodeId newId = addNode(std::move(node));
                    oldToNewId[oldId] = newId;
                    if (oldId > maxNodeId) maxNodeId = oldId;
                }
            }
        } else if (key == "links") {
            if (!expectChar('[')) return false;
            while (pos < jsonStr.size()) {
                skipWhitespace();
                if (jsonStr[pos] == ']') { pos++; break; }
                if (jsonStr[pos] == ',') { pos++; continue; }
                if (!expectChar('{')) return false;

                LinkId oldLinkId = kInvalidLinkId;
                NodeId srcNode = kInvalidNodeId, dstNode = kInvalidNodeId;
                SlotIndex srcSlot = -1, dstSlot = -1;
                uint32_t color = 0xFFAAAAAA;

                while (pos < jsonStr.size()) {
                    skipWhitespace();
                    if (jsonStr[pos] == '}') { pos++; break; }
                    if (jsonStr[pos] == ',') { pos++; continue; }
                    std::string propKey = parseString();
                    if (!expectChar(':')) return false;
                    if (propKey == "id") oldLinkId = static_cast<LinkId>(parseNumber());
                    else if (propKey == "srcNode") srcNode = static_cast<NodeId>(parseNumber());
                    else if (propKey == "srcSlot") srcSlot = static_cast<SlotIndex>(parseNumber());
                    else if (propKey == "dstNode") dstNode = static_cast<NodeId>(parseNumber());
                    else if (propKey == "dstSlot") dstSlot = static_cast<SlotIndex>(parseNumber());
                    else if (propKey == "color") color = static_cast<uint32_t>(parseNumber());
                }

                // Map old IDs to new IDs
                if (oldToNewId.count(srcNode) && oldToNewId.count(dstNode)) {
                    LinkId newLinkId = connect(oldToNewId[srcNode], srcSlot,
                                               oldToNewId[dstNode], dstSlot);
                    if (newLinkId != kInvalidLinkId) {
                        // Update color
                        for (auto& link : mLinks) {
                            if (link.id == newLinkId) {
                                link.color = color;
                                break;
                            }
                        }
                    }
                }
                if (oldLinkId > maxLinkId) maxLinkId = oldLinkId;
            }
        }

        skipWhitespace();
        if (jsonStr[pos] == ',') pos++;
    }

    // Update next IDs to avoid conflicts
    mNextNodeId = maxNodeId + 1;
    mNextLinkId = maxLinkId + 1;

    return true;
}

} // namespace mgfx::nodes
