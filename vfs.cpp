#include "vfs.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>

static std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}

static std::string unquote(const std::string& s) {
    std::string t = trim(s);
    if (t.size() >= 2 && t.front() == '"' && t.back() == '"') {
        return t.substr(1, t.size() - 2);
    }
    return t;
}

static void mkdir_recursive(const std::string& dir) {
    if (dir.empty()) return;
    std::string cur;
    for (size_t i = 0; i < dir.size(); i++) {
        cur.push_back(dir[i]);
        if (dir[i] == '/' && cur.size() > 1 && cur.back() != ':') {
            mkdir(cur.c_str(), 0777);
        }
    }
    mkdir(cur.c_str(), 0777);
}

bool IniFile::open(const std::string& path) {
    close();
    file_path = path;
    data.clear();
    dirty = false;
    opened = true;

    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return true; // new INI file

    std::string cur_sec;
    char line[2048];
    while (std::fgets(line, sizeof(line), f)) {
        std::string t = trim(line);
        if (t.empty() || t[0] == ';' || t[0] == '#') continue;
        if (t.front() == '[' && t.back() == ']') {
            cur_sec = trim(t.substr(1, t.size() - 2));
        } else {
            size_t eq = t.find('=');
            if (eq != std::string::npos) {
                std::string k = trim(t.substr(0, eq));
                std::string v = unquote(t.substr(eq + 1));
                data[cur_sec][k] = v;
            }
        }
    }
    std::fclose(f);
    return true;
}

void IniFile::close() {
    if (!opened) return;
    if (dirty && !file_path.empty()) {
        size_t sl = file_path.find_last_of('/');
        if (sl != std::string::npos) mkdir_recursive(file_path.substr(0, sl));
        FILE* f = std::fopen(file_path.c_str(), "wb");
        if (f) {
            for (const auto& [sec, kv] : data) {
                std::fprintf(f, "[%s]\n", sec.c_str());
                for (const auto& [k, v] : kv) {
                    std::fprintf(f, "%s=\"%s\"\n", k.c_str(), v.c_str());
                }
                std::fprintf(f, "\n");
            }
            std::fclose(f);
        }
    }
    opened = false;
    dirty = false;
    data.clear();
}

double IniFile::read_real(const std::string& section, const std::string& key, double def_val) const {
    auto sit = data.find(section);
    if (sit == data.end()) return def_val;
    auto kit = sit->second.find(key);
    if (kit == sit->second.end()) return def_val;
    char* endp = nullptr;
    double v = std::strtod(kit->second.c_str(), &endp);
    return (endp != kit->second.c_str()) ? v : def_val;
}

std::string IniFile::read_string(const std::string& section, const std::string& key, const std::string& def_val) const {
    auto sit = data.find(section);
    if (sit == data.end()) return def_val;
    auto kit = sit->second.find(key);
    if (kit == sit->second.end()) return def_val;
    return kit->second;
}

void IniFile::write_real(const std::string& section, const std::string& key, double val) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.6f", val);
    data[section][key] = buf;
    dirty = true;
}

void IniFile::write_string(const std::string& section, const std::string& key, const std::string& val) {
    data[section][key] = val;
    dirty = true;
}

void Vfs::init(const std::string& data_dir, const std::string& save_dir) {
    data_root = data_dir;
    save_root = save_dir;
    while (!data_root.empty() && (data_root.back() == '/' || data_root.back() == '\\')) data_root.pop_back();
    while (!save_root.empty() && (save_root.back() == '/' || save_root.back() == '\\')) save_root.pop_back();
    mkdir_recursive(save_root);
}

std::string Vfs::normalize_save_path(const std::string& rel) const {
    std::string s = rel;
    for (char& c : s) if (c == '\\') c = '/';
    // If already rooted in save_root, keep it
    if (s.rfind(save_root, 0) == 0) return s;
    // Strip leading slashes or drive letters
    while (!s.empty() && s.front() == '/') s.erase(s.begin());
    if (s.size() >= 2 && s[1] == ':') s = s.substr(2);
    while (!s.empty() && s.front() == '/') s.erase(s.begin());
    return save_root + "/" + s;
}

std::string Vfs::resolve_data_path(const std::string& rel) const {
    std::string s = rel;
    for (char& c : s) if (c == '\\') c = '/';
    while (!s.empty() && s.front() == '/') s.erase(s.begin());
    return data_root + "/" + s;
}

bool Vfs::file_exists(const std::string& rel) const {
    struct stat st{};
    std::string sp = normalize_save_path(rel);
    if (stat(sp.c_str(), &st) == 0 && S_ISREG(st.st_mode)) return true;
    std::string dp = resolve_data_path(rel);
    if (stat(dp.c_str(), &st) == 0 && S_ISREG(st.st_mode)) return true;
    return false;
}

bool Vfs::file_delete(const std::string& rel) const {
    std::string sp = normalize_save_path(rel);
    return std::remove(sp.c_str()) == 0;
}

bool Vfs::file_rename(const std::string& old_rel, const std::string& new_rel) const {
    std::string a = normalize_save_path(old_rel);
    std::string b = normalize_save_path(new_rel);
    return std::rename(a.c_str(), b.c_str()) == 0;
}

bool Vfs::dir_exists(const std::string& rel) const {
    struct stat st{};
    std::string sp = normalize_save_path(rel);
    return stat(sp.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool Vfs::dir_create(const std::string& rel) const {
    std::string sp = normalize_save_path(rel);
    mkdir_recursive(sp);
    return true;
}

int Vfs::file_attributes(const std::string& rel) const {
    struct stat st{};
    std::string sp = normalize_save_path(rel);
    if (stat(sp.c_str(), &st) != 0) return -1;
    if (S_ISDIR(st.st_mode)) return 16; // fa_directory
    return 32; // fa_archive
}

static bool wildcard_match(const char* pat, const char* str) {
    while (*pat) {
        if (*pat == '*') {
            while (*pat == '*') pat++;
            if (!*pat) return true;
            while (*str) {
                if (wildcard_match(pat, str)) return true;
                str++;
            }
            return false;
        } else if (*pat == '?' || std::tolower((unsigned char)*pat) == std::tolower((unsigned char)*str)) {
            if (!*str) return false;
            pat++; str++;
        } else {
            return false;
        }
    }
    return *str == 0;
}

std::string Vfs::find_first(const std::string& mask, int /*attr*/) {
    find_results.clear();
    find_idx = 0;
    std::string full = normalize_save_path(mask);
    std::string dir = save_root;
    std::string pat = "*";
    size_t sl = full.find_last_of('/');
    if (sl != std::string::npos) {
        dir = full.substr(0, sl);
        pat = full.substr(sl + 1);
    }
    DIR* dp = opendir(dir.c_str());
    if (!dp) return "";
    struct dirent* ent;
    while ((ent = readdir(dp)) != nullptr) {
        std::string nm = ent->d_name;
        if (nm == "." || nm == "..") continue;
        if (wildcard_match(pat.c_str(), nm.c_str())) {
            find_results.push_back(nm);
        }
    }
    closedir(dp);
    std::sort(find_results.begin(), find_results.end());
    if (find_results.empty()) return "";
    return find_results[find_idx++];
}

std::string Vfs::find_next() {
    if (find_idx >= find_results.size()) return "";
    return find_results[find_idx++];
}

void Vfs::find_close() {
    find_results.clear();
    find_idx = 0;
}
