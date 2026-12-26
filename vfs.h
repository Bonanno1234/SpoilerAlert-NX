#pragma once
#include <string>
#include <vector>
#include <unordered_map>

class IniFile {
public:
    bool open(const std::string& path);
    void close();
    double read_real(const std::string& section, const std::string& key, double def_val) const;
    std::string read_string(const std::string& section, const std::string& key, const std::string& def_val) const;
    void write_real(const std::string& section, const std::string& key, double val);
    void write_string(const std::string& section, const std::string& key, const std::string& val);
    bool is_open() const { return opened; }

private:
    bool opened = false;
    bool dirty = false;
    std::string file_path;
    // section -> (key -> value)
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> data;
};

class Vfs {
public:
    std::string data_root; // read-only data directory (data.win, *.ogg)
    std::string save_root; // writable save directory

    IniFile gm_ini;
    IniFile fs_ini;

    void init(const std::string& data_dir, const std::string& save_dir);
    std::string normalize_save_path(const std::string& rel) const;
    std::string resolve_data_path(const std::string& rel) const;

    bool file_exists(const std::string& rel) const;
    bool file_delete(const std::string& rel) const;
    bool file_rename(const std::string& old_rel, const std::string& new_rel) const;
    bool dir_exists(const std::string& rel) const;
    bool dir_create(const std::string& rel) const;
    int file_attributes(const std::string& rel) const;

    // Wildcard find (for FS_file_find_first / next / close)
    std::string find_first(const std::string& mask, int attr);
    std::string find_next();
    void find_close();

private:
    std::vector<std::string> find_results;
    size_t find_idx = 0;
};
