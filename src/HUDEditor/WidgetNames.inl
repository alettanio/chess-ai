/**
 * @brief Resolve the editor-only sidecar file path for widget names next to a .hud file.
 * @param hudPath Path to the binary .hud file.
 * @return Sibling .names path (e.g. "Engine/assets/hud/hud.names").
 */
static std::string WidgetNamesPath(const std::string& hudPath) {
    std::filesystem::path p(hudPath);
    if (p.extension() == ".hud") {
        p.replace_extension(".names");
    } else {
        p += ".names";
    }
    return p.string();
}

/**
 * @brief Strip line-breaking and null characters so sidecar entries stay single-line.
 * @param raw Raw user-provided widget name.
 * @return Sanitized single-line widget name.
 */
static std::string SanitizeWidgetName(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (char c : raw) {
        if (c == '\r' || c == '\n' || c == '\0') continue;
        out.push_back(c);
    }
    return out;
}

/**
 * @brief Return the editor display name for a widget, falling back to its type name.
 * @param node Widget node to describe.
 * @return Custom name when assigned, otherwise the widget type label.
 */
std::string DisplayName(const EditorNode& node) const {
    return node.name.empty() ? std::string(WidgetTypeName(node.type)) : node.name;
}

/**
 * @brief Ensure every editor node has a unique non-zero 32-bit WidgetId (>= 2; 1 is reserved for root).
 * Preserves all valid existing IDs so runtime bindings and sidecar name mappings remain stable.
 */
void EnsureWidgetIds() {
    std::unordered_set<uint32_t> used;
    used.insert(1);
    for (const auto& n : nodes) {
        if (n.id >= 2) used.insert(n.id);
    }
    auto allocUnique = [&]() -> uint32_t {
        uint64_t candidate = std::max<uint32_t>(nextNodeId, 5000u);
        while (candidate <= UINT32_MAX &&
               (candidate < 2 || used.count(static_cast<uint32_t>(candidate)) ||
                PopupLayouts::Custom(static_cast<uint32_t>(candidate)))) {
            ++candidate;
        }
        if (candidate > UINT32_MAX) {
            for (uint64_t id = 5000u; id <= UINT32_MAX; ++id) {
                if (!used.count(static_cast<uint32_t>(id)) && !PopupLayouts::Custom(static_cast<uint32_t>(id))) {
                    candidate = id;
                    break;
                }
            }
        }
        const uint32_t allocated = static_cast<uint32_t>(std::min<uint64_t>(candidate, UINT32_MAX));
        used.insert(allocated);
        nextNodeId = allocated < UINT32_MAX ? static_cast<uint32_t>(allocated + 1) : static_cast<uint32_t>(UINT32_MAX);
        return allocated;
    };
    std::unordered_set<uint32_t> seen;
    seen.insert(1);
    for (auto& n : nodes) {
        if (n.id >= 2 && seen.insert(n.id).second) continue;
        n.id = allocUnique();
        seen.insert(n.id);
    }
}

/**
 * @brief Save editor-only widget names into a sidecar .names file keyed by 32-bit WidgetId.
 * @param hudPath Path to the companion .hud file.
 * @return True on success.
 */
bool SaveWidgetNames(const std::string& hudPath) const {
    const std::string namesPath = WidgetNamesPath(hudPath);
    std::vector<std::pair<uint32_t, std::string>> entries;
    entries.reserve(nodes.size());
    for (const auto& n : nodes) {
        const std::string clean = SanitizeWidgetName(n.name);
        if (!clean.empty() && n.id >= 2) {
            entries.emplace_back(n.id, clean);
        }
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });

    std::ofstream out(namesPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;
    out << "# BPP HUD Editor widget names (editor-only; never read by app.exe)\n";
    out << "# <WidgetId>=<Name>\n";
    for (const auto& [id, name] : entries) {
        out << id << '=' << name << '\n';
    }
    return out.good();
}

/**
 * @brief Load editor-only widget names from the sidecar .names file if present.
 * Missing files are ignored so standalone .hud files open cleanly without names.
 * @param hudPath Path to the companion .hud file.
 */
void LoadWidgetNames(const std::string& hudPath) {
    const std::string namesPath = WidgetNamesPath(hudPath);
    std::ifstream in(namesPath, std::ios::binary);
    if (!in.is_open()) return;

    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const size_t sep = line.find('=');
        if (sep == std::string::npos || sep == 0) continue;

        uint64_t parsed = 0;
        bool validId = true;
        for (size_t i = 0; i < sep; ++i) {
            const char c = line[i];
            if (c < '0' || c > '9') { validId = false; break; }
            parsed = parsed * 10u + static_cast<uint32_t>(c - '0');
            if (parsed > UINT32_MAX) { validId = false; break; }
        }
        if (!validId || parsed < 2) continue;

        const std::string name = SanitizeWidgetName(line.substr(sep + 1));
        if (name.empty()) continue;
        if (EditorNode* node = FindNode(static_cast<uint32_t>(parsed))) {
            node->name = name;
        }
    }
}
