#include "menu.h"

#include <algorithm>

const char NAME_GRID[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_ ";  // + OK as cell 39

namespace {

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

}  // namespace

std::string Menu::title() const {
    switch (mode) {
        case NAME:
            switch (nameAct) {
                case NEW_PROJECT: return "NEW PROJECT";
                case NEW_SONG: return "NEW SONG IN " + project;
                case RENAME_PROJECT: return "RENAME PROJECT";
                case RENAME_SONG: return "RENAME SONG";
                default: return "NAME";
            }
        default:
            return level == 0 ? "PROJECTS" : project;
    }
}

void Menu::refresh(MenuHost& h) {
    if (level == 0) {
        items = h.lib->projects();
        entries = int(items.size());
        items.push_back("+ NEW PROJECT");
        if (h.canQuit) items.push_back("QUIT SINUSBOX");
    } else {
        items = h.lib->songs(project);
        entries = int(items.size());
        items.push_back("+ NEW SONG");
    }
    cursor = std::max(0, std::min(cursor, int(items.size()) - 1));
}

void Menu::show(MenuHost& h) {
    open = true;
    mode = LIST;
    cursor = 0;
    if (!h.lib->project.empty()) {
        level = 1;
        project = h.lib->project;
        refresh(h);
        for (int i = 0; i < entries; i++)
            if (items[i] == h.lib->song) cursor = i;
    } else {
        level = 0;
        refresh(h);
    }
}

void Menu::button(MenuHost& h, Btn b) {
    auto startName = [&](Act act, const std::string& initial) {
        mode = NAME;
        nameAct = act;
        name = initial;
        grid = 0;
    };
    auto ask = [&](const std::string& q, Act act) {
        mode = CONFIRM;
        question = q;
        confirmAct = act;
    };
    auto options = [&](Act act, std::vector<std::string> o) {
        mode = OPTIONS;
        optAct = act;
        opts = std::move(o);
        optCursor = 0;
    };
    auto enterProject = [&](const std::string& p) {
        level = 1;
        project = p;
        cursor = 0;
        mode = LIST;
        refresh(h);
    };
    auto loadSong = [&](const std::string& s) {
        h.lock();
        bool ok = h.engine->load(h.lib->songPath(project, s).c_str());
        h.unlock();
        if (!ok) { h.toast("COULD NOT LOAD " + s); return; }
        h.lib->project = project;
        h.lib->song = s;
        h.lib->saveCurrent();
        h.persist();
        h.changed();
        h.toast("LOADED " + s);
        open = false;
    };
    auto saveSong = [&](const std::string& s) {
        h.lock();
        bool ok = h.engine->save(h.lib->songPath(project, s).c_str());
        h.unlock();
        if (!ok) { h.toast("SAVE FAILED"); return; }
        h.lib->project = project;
        h.lib->song = s;
        h.lib->saveCurrent();
        h.persist();
        h.changed();
        h.toast("SAVED " + s);
        open = false;
    };

    switch (mode) {
        case LIST: {
            int n = int(items.size());
            if (b == B_UP) cursor = (cursor + n - 1) % n;
            else if (b == B_DOWN) cursor = (cursor + 1) % n;
            else if (b == B_A) {
                if (cursor < entries) {
                    if (level == 0) enterProject(items[cursor]);
                    else loadSong(items[cursor]);
                } else if (level == 0) {
                    if (items[cursor][0] == '+') startName(NEW_PROJECT, "");
                    else h.quit();
                } else {
                    startName(NEW_SONG, "");
                }
            } else if (b == B_Y && cursor < entries) {
                target = items[cursor];
                if (level == 0) options(PROJECT_OPTS, {"OPEN", "RENAME", "DELETE"});
                else options(SONG_OPTS, {"LOAD", "SAVE CURRENT HERE", "RENAME", "DELETE"});
            } else if (b == B_B) {
                if (level == 1) {
                    std::string p = project;
                    level = 0;
                    refresh(h);
                    for (int i = 0; i < entries; i++)
                        if (items[i] == p) cursor = i;
                } else {
                    open = false;
                }
            } else if (b == B_MENU) {
                open = false;
            }
            break;
        }
        case OPTIONS: {
            int n = int(opts.size());
            if (b == B_UP) optCursor = (optCursor + n - 1) % n;
            else if (b == B_DOWN) optCursor = (optCursor + 1) % n;
            else if (b == B_B || b == B_MENU) mode = LIST;
            else if (b == B_A) {
                const std::string& o = opts[optCursor];
                if (optAct == PROJECT_OPTS) {
                    if (o == "OPEN") enterProject(target);
                    else if (o == "RENAME") startName(RENAME_PROJECT, target);
                    else ask("DELETE PROJECT " + target + " AND ALL ITS SONGS?", DELETE_PROJECT);
                } else if (optAct == SONG_OPTS) {
                    if (o == "LOAD") loadSong(target);
                    else if (o == "SAVE CURRENT HERE") ask("OVERWRITE " + target + " WITH THE CURRENT STATE?", OVERWRITE_SONG);
                    else if (o == "RENAME") startName(RENAME_SONG, target);
                    else ask("DELETE SONG " + target + "?", DELETE_SONG);
                } else if (optAct == NEW_SONG_SOURCE) {
                    if (optCursor == 1) {
                        h.lock();
                        h.engine->defaults();
                        for (int sc = 0; sc < 2; sc++)
                            for (int i = 0; i < NTRACKS; i++) h.engine->impulse(sc, i, false);
                        h.unlock();
                    }
                    saveSong(target);
                }
            }
            break;
        }
        case NAME: {
            int col = grid % NAME_COLS, row = grid / NAME_COLS, rows = NAME_CELLS / NAME_COLS;
            if (b == B_LEFT) col = (col + NAME_COLS - 1) % NAME_COLS;
            else if (b == B_RIGHT) col = (col + 1) % NAME_COLS;
            else if (b == B_UP) row = (row + rows - 1) % rows;
            else if (b == B_DOWN) row = (row + 1) % rows;
            grid = row * NAME_COLS + col;
            bool confirm = b == B_START || (b == B_A && grid == NAME_CELLS - 1);
            if (b == B_A && !confirm) {
                if (int(name.size()) < NAME_MAX_LEN) name += NAME_GRID[grid];
            } else if (b == B_B) {
                if (!name.empty()) name.pop_back();
                else { mode = LIST; refresh(h); }
            } else if (b == B_MENU) {
                mode = LIST;
                refresh(h);
            } else if (confirm) {
                std::string nm = trim(name);
                if (nm.empty()) { h.toast("TYPE A NAME FIRST"); break; }
                switch (nameAct) {
                    case NEW_PROJECT:
                        if (!h.lib->createProject(nm)) { h.toast(nm + " ALREADY EXISTS"); break; }
                        h.persist();
                        enterProject(nm);
                        break;
                    case NEW_SONG:
                        if (h.lib->songExists(project, nm)) { h.toast(nm + " ALREADY EXISTS"); break; }
                        target = nm;
                        options(NEW_SONG_SOURCE, {"KEEP CURRENT SOUND", "FRESH START"});
                        break;
                    case RENAME_PROJECT:
                        if (nm != target && !h.lib->renameProject(target, nm)) { h.toast("NAME TAKEN"); break; }
                        h.persist();
                        mode = LIST;
                        refresh(h);
                        break;
                    case RENAME_SONG:
                        if (nm != target && !h.lib->renameSong(project, target, nm)) { h.toast("NAME TAKEN"); break; }
                        h.persist();
                        mode = LIST;
                        refresh(h);
                        break;
                    default: break;
                }
            }
            break;
        }
        case CONFIRM:
            if (b == B_B || b == B_MENU) { mode = LIST; break; }
            if (b != B_A) break;
            mode = LIST;
            if (confirmAct == DELETE_PROJECT) {
                h.toast(h.lib->deleteProject(target) ? "DELETED " + target : "DELETE FAILED");
                h.persist();
                refresh(h);
            } else if (confirmAct == DELETE_SONG) {
                h.toast(h.lib->deleteSong(project, target) ? "DELETED " + target : "DELETE FAILED");
                h.persist();
                refresh(h);
            } else if (confirmAct == OVERWRITE_SONG) {
                saveSong(target);
            }
            break;
    }
}
