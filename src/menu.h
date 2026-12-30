// The MENU screen: projects -> songs, with naming, options and confirmations.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "engine.h"
#include "input.h"
#include "library.h"

struct MenuHost {
    Engine* engine;
    Library* lib;
    std::function<void()> lock, unlock;     // audio lock around engine access
    std::function<void(const std::string&)> toast;
    std::function<void()> changed;          // after load/new: state is clean
    std::function<void()> persist;          // flush storage (web)
    std::function<void()> quit;
    bool canQuit = true;
};

constexpr int NAME_MAX_LEN = 16;
extern const char NAME_GRID[];  // 40 cells: A-Z 0-9 - _ space, last cell is OK
constexpr int NAME_COLS = 10, NAME_CELLS = 40;

struct Menu {
    enum Mode { LIST, OPTIONS, NAME, CONFIRM };
    enum Act { NONE, NEW_PROJECT, NEW_SONG, RENAME_PROJECT, RENAME_SONG, DELETE_PROJECT, DELETE_SONG,
               OVERWRITE_SONG, NEW_SONG_SOURCE, PROJECT_OPTS, SONG_OPTS };

    bool open = false;
    Mode mode = LIST;
    int level = 0;             // 0 projects, 1 songs of `project`
    std::string project;
    std::vector<std::string> items;
    int cursor = 0;

    std::vector<std::string> opts;
    int optCursor = 0;
    Act optAct = NONE;
    std::string target;        // item the options/confirm/name refer to

    std::string name;
    int grid = 0;
    Act nameAct = NONE;

    std::string question;
    Act confirmAct = NONE;

    void show(MenuHost& h);
    void refresh(MenuHost& h);
    void button(MenuHost& h, Btn b);
    std::string title() const;
    // index of the first real entry after the named ones (projects/songs)
    int entries = 0;
};
