#include "library.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

void mkdirs(const std::string& path) {
    std::string cur;
    for (size_t i = 0; i < path.size(); i++) {
        cur += path[i];
        if ((path[i] == '/' && i > 0) || i + 1 == path.size()) mkdir(cur.c_str(), 0755);
    }
}

bool isDir(const std::string& p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

std::vector<std::string> list(const std::string& dir, bool dirs, const char* ext) {
    std::vector<std::string> out;
    DIR* d = opendir(dir.c_str());
    if (!d) return out;
    while (dirent* e = readdir(d)) {
        std::string n = e->d_name;
        if (n == "." || n == "..") continue;
        bool dirEntry = isDir(dir + "/" + n);
        if (dirs && dirEntry) out.push_back(n);
        if (!dirs && !dirEntry && ext) {
            size_t el = strlen(ext);
            if (n.size() > el && n.compare(n.size() - el, el, ext) == 0) out.push_back(n.substr(0, n.size() - el));
        }
    }
    closedir(d);
    std::sort(out.begin(), out.end());
    return out;
}

}  // namespace

std::string defaultDataDir() {
    if (const char* d = getenv("SINUSBOX_DATA")) return d;
#ifdef __EMSCRIPTEN__
    return "/data";
#else
    if (const char* x = getenv("XDG_DATA_HOME")) return std::string(x) + "/sinusbox";
    if (const char* h = getenv("HOME")) return std::string(h) + "/.local/share/sinusbox";
    return "sinusbox-data";
#endif
}

void Library::init(const std::string& rootDir) {
    root = rootDir;
    mkdirs(root + "/projects");
    loadCurrent();
}

std::vector<std::string> Library::projects() const { return list(root + "/projects", true, nullptr); }
std::vector<std::string> Library::songs(const std::string& p) const { return list(projectDir(p), false, ".song"); }
std::string Library::projectDir(const std::string& p) const { return root + "/projects/" + p; }
std::string Library::songPath(const std::string& p, const std::string& s) const { return projectDir(p) + "/" + s + ".song"; }
bool Library::projectExists(const std::string& p) const { return isDir(projectDir(p)); }
bool Library::songExists(const std::string& p, const std::string& s) const {
    struct stat st;
    return stat(songPath(p, s).c_str(), &st) == 0;
}

bool Library::createProject(const std::string& p) const {
    if (p.empty() || projectExists(p)) return false;
    return mkdir(projectDir(p).c_str(), 0755) == 0;
}

bool Library::renameProject(const std::string& from, const std::string& to) {
    if (to.empty() || projectExists(to)) return false;
    if (rename(projectDir(from).c_str(), projectDir(to).c_str()) != 0) return false;
    if (project == from) { project = to; saveCurrent(); }
    return true;
}

bool Library::deleteProject(const std::string& p) {
    for (const auto& s : songs(p)) remove(songPath(p, s).c_str());
    bool ok = rmdir(projectDir(p).c_str()) == 0;
    if (ok && project == p) { project.clear(); song.clear(); saveCurrent(); }
    return ok;
}

bool Library::renameSong(const std::string& p, const std::string& from, const std::string& to) {
    if (to.empty() || songExists(p, to)) return false;
    if (rename(songPath(p, from).c_str(), songPath(p, to).c_str()) != 0) return false;
    if (project == p && song == from) { song = to; saveCurrent(); }
    return true;
}

bool Library::deleteSong(const std::string& p, const std::string& s) {
    bool ok = remove(songPath(p, s).c_str()) == 0;
    if (ok && project == p && song == s) { song.clear(); saveCurrent(); }
    return ok;
}

void Library::saveCurrent() const {
    FILE* f = fopen((root + "/current.txt").c_str(), "w");
    if (!f) return;
    fprintf(f, "%s\n%s\n", project.c_str(), song.c_str());
    fclose(f);
}

void Library::loadCurrent() {
    FILE* f = fopen((root + "/current.txt").c_str(), "r");
    if (!f) return;
    char a[128] = {}, b[128] = {};
    if (fgets(a, sizeof a, f)) a[strcspn(a, "\n")] = 0;
    if (fgets(b, sizeof b, f)) b[strcspn(b, "\n")] = 0;
    fclose(f);
    project = a;
    song = b;
    if (!project.empty() && !projectExists(project)) { project.clear(); song.clear(); }
}
