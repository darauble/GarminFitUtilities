#include "IniFile.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace darauble::core {

std::vector<std::pair<std::string, std::string>>::iterator
IniFile::Section::find(const std::string& key) {
    return std::find_if(entries.begin(), entries.end(),
                        [&](const auto& kv) { return kv.first == key; });
}

std::vector<std::pair<std::string, std::string>>::const_iterator
IniFile::Section::find(const std::string& key) const {
    return std::find_if(entries.begin(), entries.end(),
                        [&](const auto& kv) { return kv.first == key; });
}

std::string IniFile::Trim(const std::string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return "";
    }
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

void IniFile::SplitPath(const std::string& path, std::string& section, std::string& key) {
    // wxConfig paths look like "/Section/Key" or "/RootKey" or "Section/Key".
    std::string p = path;
    if (!p.empty() && p.front() == '/') {
        p.erase(p.begin());
    }

    size_t lastSlash = p.find_last_of('/');
    if (lastSlash == std::string::npos) {
        section = "";
        key = p;
    } else {
        section = p.substr(0, lastSlash);
        key = p.substr(lastSlash + 1);
    }
}

IniFile::Section* IniFile::FindSection(const std::string& name) {
    for (auto& s : m_sections) {
        if (s.name == name) {
            return &s;
        }
    }
    return nullptr;
}

const IniFile::Section* IniFile::FindSection(const std::string& name) const {
    for (const auto& s : m_sections) {
        if (s.name == name) {
            return &s;
        }
    }
    return nullptr;
}

IniFile::Section& IniFile::EnsureSection(const std::string& name) {
    if (Section* s = FindSection(name)) {
        return *s;
    }
    m_sections.push_back(Section{name, {}});
    return m_sections.back();
}

bool IniFile::Load(const std::string& path) {
    m_sections.clear();

    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        // Missing file is a valid empty config.
        return true;
    }

    std::string currentSection;  // root
    std::string line;
    while (std::getline(file, line)) {
        // Strip a trailing CR for CRLF tolerance.
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        std::string trimmed = Trim(line);
        if (trimmed.empty()) {
            continue;
        }
        if (trimmed.front() == '#' || trimmed.front() == ';') {
            continue;  // comment
        }

        if (trimmed.front() == '[' && trimmed.back() == ']') {
            currentSection = Trim(trimmed.substr(1, trimmed.size() - 2));
            EnsureSection(currentSection);
            continue;
        }

        size_t eq = trimmed.find('=');
        if (eq == std::string::npos) {
            continue;  // malformed; skip
        }

        std::string key = Trim(trimmed.substr(0, eq));
        std::string value = Trim(trimmed.substr(eq + 1));

        Section& sec = EnsureSection(currentSection);
        auto it = sec.find(key);
        if (it != sec.entries.end()) {
            it->second = value;
        } else {
            sec.entries.emplace_back(key, value);
        }
    }

    return true;
}

bool IniFile::Save(const std::string& path) const {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file.is_open()) {
        return false;
    }

    // Emit root section first (entries with no section header), then named
    // sections in their original order. wxFileConfig writes root entries with no
    // header line, which is exactly what we reproduce here.
    bool firstBlock = true;

    auto writeSection = [&](const Section& s) {
        if (s.name.empty()) {
            for (const auto& kv : s.entries) {
                file << kv.first << '=' << kv.second << '\n';
            }
        } else {
            if (!firstBlock) {
                // wxFileConfig does not add blank lines between groups; keep tight.
            }
            file << '[' << s.name << "]\n";
            for (const auto& kv : s.entries) {
                file << kv.first << '=' << kv.second << '\n';
            }
        }
        firstBlock = false;
    };

    // Root first.
    if (const Section* root = FindSection("")) {
        writeSection(*root);
    }
    for (const auto& s : m_sections) {
        if (s.name.empty()) {
            continue;
        }
        writeSection(s);
    }

    return static_cast<bool>(file);
}

bool IniFile::HasKey(const std::string& path) const {
    std::string section, key;
    SplitPath(path, section, key);
    const Section* s = FindSection(section);
    if (!s) {
        return false;
    }
    return s->find(key) != s->entries.end();
}

std::string IniFile::GetString(const std::string& path, const std::string& def) const {
    std::string section, key;
    SplitPath(path, section, key);
    const Section* s = FindSection(section);
    if (!s) {
        return def;
    }
    auto it = s->find(key);
    return it != s->entries.end() ? it->second : def;
}

long IniFile::GetLong(const std::string& path, long def) const {
    if (!HasKey(path)) {
        return def;
    }
    std::string v = GetString(path);
    if (v.empty()) {
        return def;
    }
    try {
        return std::stol(v);
    } catch (...) {
        return def;
    }
}

bool IniFile::GetBool(const std::string& path, bool def) const {
    if (!HasKey(path)) {
        return def;
    }
    std::string v = GetString(path);
    if (v.empty()) {
        return def;
    }
    return v != "0" && v != "false" && v != "False";
}

void IniFile::SetString(const std::string& path, const std::string& value) {
    std::string section, key;
    SplitPath(path, section, key);
    Section& s = EnsureSection(section);
    auto it = s.find(key);
    if (it != s.entries.end()) {
        it->second = value;
    } else {
        s.entries.emplace_back(key, value);
    }
}

void IniFile::SetLong(const std::string& path, long value) {
    SetString(path, std::to_string(value));
}

void IniFile::SetBool(const std::string& path, bool value) {
    SetString(path, value ? "1" : "0");
}

void IniFile::DeleteKey(const std::string& path) {
    std::string section, key;
    SplitPath(path, section, key);
    Section* s = FindSection(section);
    if (!s) {
        return;
    }
    auto it = s->find(key);
    if (it != s->entries.end()) {
        s->entries.erase(it);
    }
}

void IniFile::DeleteGroup(const std::string& path) {
    std::string name = path;
    while (!name.empty() && name.front() == '/') name.erase(0, 1);
    while (!name.empty() && name.back() == '/') name.pop_back();
    if (name.empty()) {
        return;
    }
    const std::string prefix = name + "/";
    m_sections.erase(std::remove_if(m_sections.begin(), m_sections.end(),
                                    [&](const Section& s) {
                                        return s.name == name || s.name.rfind(prefix, 0) == 0;
                                    }),
                     m_sections.end());
}

} // namespace darauble::core
