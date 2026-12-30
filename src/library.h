// Projects and songs on disk:  <root>/projects/<PROJECT>/<SONG>.song
// plus <root>/work.proj (the live state) and <root>/current.txt (open song).
#pragma once
#include <string>
#include <vector>

struct Library {
    std::string root;
    std::string project, song;  // the song that is open; empty = unsaved

    void init(const std::string& rootDir);
    std::vector<std::string> projects() const;
    std::vector<std::string> songs(const std::string& p) const;

    std::string projectDir(const std::string& p) const;
    std::string songPath(const std::string& p, const std::string& s) const;
    std::string workPath() const { return root + "/work.proj"; }

    bool createProject(const std::string& p) const;
    bool renameProject(const std::string& from, const std::string& to);
    bool deleteProject(const std::string& p);
    bool renameSong(const std::string& p, const std::string& from, const std::string& to);
    bool deleteSong(const std::string& p, const std::string& s);
    bool songExists(const std::string& p, const std::string& s) const;
    bool projectExists(const std::string& p) const;

    void saveCurrent() const;
    void loadCurrent();
};

std::string defaultDataDir();
