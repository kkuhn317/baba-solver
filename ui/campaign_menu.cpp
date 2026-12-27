#include "window.h"
#include "playback.h"
#include "../engine/campaign.h"
#include <commdlg.h>

namespace {
bool ChooseInstallation(HWND hwnd, std::filesystem::path& root) {
    wchar_t file[MAX_PATH] = {};
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = hwnd;
    dialog.lpstrTitle = L"Select Data\\values.lua in your Baba Is You installation";
    dialog.lpstrFilter = L"Game tile table\0values.lua\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) return false;
    root = std::filesystem::path(file).parent_path().parent_path();
    return true;
}
}

void ShowCampaign(HWND hwnd) {
    static std::filesystem::path root = LR"(C:\Program Files (x86)\Steam\steamapps\common\Baba Is You)";
    static std::vector<CampaignEntry> entries;
    static const size_t localCount = levels.size();
    static std::vector<int> indices;
    for (;;) {
        if (entries.empty()) {
            try {
                if (!std::filesystem::exists(root / "Data" / "values.lua") && !ChooseInstallation(hwnd, root)) return;
                entries = ReadCampaign(root);
                indices.assign(entries.size(), -1);
            } catch (const std::exception& error) {
                MessageBoxA(hwnd, error.what(), "Cannot load campaign", MB_ICONERROR);
                return;
            }
        }
        HMENU menu = CreatePopupMenu();
        HMENU playable = CreatePopupMenu();
        AppendMenuA(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(playable), "Playable levels");
        AppendMenuA(menu, MF_SEPARATOR, 0, nullptr);
        std::map<std::string, HMENU> worlds;
        for (size_t i = 0; i < entries.size(); ++i) {
            auto& e = entries[i];
            auto& sub = worlds[e.world];
            if (!sub) {
                sub = CreatePopupMenu();
                AppendMenuA(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(sub), e.world.c_str());
            }
            auto label = (e.number >= 0 ? std::to_string(e.number) + "  " : "") + e.board.title;
            if (e.reason.empty()) {
                AppendMenuA(playable, MF_STRING, i+1, (e.world + "  /  " + label).c_str());
            } else {
                label += "  -  " + e.reason.substr(0, 42);
            }
            AppendMenuA(sub, MF_STRING, i+1, label.c_str());
        }
        AppendMenuA(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuA(menu, MF_STRING, entries.size()+1, "Choose installation...");
        POINT pt{10, 10};
        ClientToScreen(hwnd, &pt);
        int selected = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd, nullptr);
        DestroyMenu(menu);
        if (!selected) return;
        if (selected > entries.size()) {
            if (!ChooseInstallation(hwnd, root)) return;
            entries.clear();
            continue;
        }
        auto& e = entries[selected-1];
        if (!e.reason.empty()) {
            MessageBoxA(hwnd, e.reason.c_str(), (e.board.title + " - unsupported").c_str(), MB_ICONINFORMATION);
            return;
        }
        if (indices[selected-1] < 0) {
            // Append the playable set only on first selection so Page Up/Down can cycle it.
            levels.resize(localCount);
            for (size_t i = 0; i < entries.size(); ++i) {
                if (!entries[i].reason.empty()) continue;
                indices[i] = static_cast<int>(levels.size());
                levels.push_back(entries[i].board);
            }
        }
        ClearSolution();
        LoadLevel(indices[selected-1], hwnd);
        RestoreGameWindowTitle(hwnd);
        InvalidateRect(hwnd, nullptr, TRUE);
        return;
    }
}
