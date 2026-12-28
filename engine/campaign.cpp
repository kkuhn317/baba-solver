#include "campaign.h"
#include "../definitions.h"
#include <algorithm>
#include <charconv>
#include <cctype>
#include <fstream>
#include <regex>
#include <set>
#include <stdexcept>
#include <gdiplus.h>

namespace {
namespace fs = std::filesystem;
using Fields = std::map<std::string, std::string>;
using Inflate = int (*)(unsigned char*, unsigned long*, const unsigned char*, unsigned long);

Inflate LoadInflater() {
    // Use a trusted absolute path, never search the level folder for DLLs.
    static HMODULE library = LoadLibraryExW(
        L"C:\\Program Files\\Git\\mingw64\\bin\\zlib1.dll", nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto fn = library ? reinterpret_cast<Inflate>(GetProcAddress(library, "uncompress")) : nullptr;
    if (!fn) throw std::runtime_error("Install 64-bit Git for Windows in Program Files for zlib support.");
    return fn;
}

Fields Metadata(const fs::path& path) {
    std::ifstream file(path);
    Fields result;
    std::string section, line;
    while (std::getline(file, line)) {
        if (line.empty()) continue;
        if (line.front() == '[') section = line;
        else if (auto eq = line.find('='); eq != std::string::npos)
            result[section + line.substr(0, eq)] = line.substr(eq + 1);
    }
    return result;
}

struct Tile { std::string key, name, color, active; };
using Tiles = std::map<int, Tile>;

void RegisterPairs(const std::set<std::string>& names) {
    for (auto name : names) {
        if (!names.count("text_"+name)) continue;
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c){ return std::toupper(c); });
        RegisterNoun(name);
    }
}

Tiles ReadTiles(const fs::path& path) {
    // Read the tile table as data. Never execute Lua from an installation.
    std::ifstream file(path);
    std::regex object(R"(^\s*(object\d+)\s*=)");
    std::regex color(R"(^\s*(colour|active)\s*=\s*\{(\d+),\s*(\d+)\})");
    std::regex name(R"re(^\s*name\s*=\s*"([^"]+)")re");
    std::regex tile(R"(^\s*tile\s*=\s*\{(\d+),\s*(\d+)\})");
    Tiles tiles;
    Tile current;
    std::smatch match;
    std::string line;
    while (std::getline(file, line)) {
        if (line.size() > 256) continue;
        if (std::regex_search(line, match, object)) current = {match[1].str(), ""};
        else if (!current.key.empty()) {
            if (std::regex_search(line, match, name)) current.name = match[1];
            if (std::regex_search(line, match, color)) {
                auto& target = match[1] == "active" ? current.active : current.color;
                target = match[2].str() + "," + match[3].str();
            }
            if (std::regex_search(line, match, tile)) {
                int x = std::stoi(match[1]), y = std::stoi(match[2]);
                if (x < 256 && y < 256) tiles[x + 256*y] = current;
                current = {};
            }
        }
    }
    if (tiles.empty()) throw std::runtime_error("Cannot read the tile list in Data\\values.lua.");
    return tiles;
}

using Palette = std::map<std::string, COLORREF>;
struct PaletteReader {
    ULONG_PTR token = 0;
    std::map<std::string, Palette> cache;
    PaletteReader() {
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&token, &input, nullptr);
    }
    ~PaletteReader() { if (token) Gdiplus::GdiplusShutdown(token); }

    void apply(const fs::path& data, Fields& fields, const Tiles& tiles, LevelDef& board) {
        const auto& file = fields["[general]palette"];
        if (!token || file.empty() || file.find_first_of("\\/:") != std::string::npos ||
            fs::path(file).extension() != ".png") return;
        auto [it, fresh] = cache.try_emplace(file);
        auto& palette = it->second;
        if (fresh) {
            Gdiplus::Bitmap png((data / "Palettes" / file).c_str());
            if (png.GetLastStatus() != Gdiplus::Ok || png.GetWidth() > 64 || png.GetHeight() > 64) return;
            for (unsigned y=0; y<png.GetHeight(); ++y) {
                for (unsigned x=0; x<png.GetWidth(); ++x) {
                    Gdiplus::Color pixel;
                    if (png.GetPixel(x,y,&pixel) == Gdiplus::Ok)
                        palette[std::to_string(x)+","+std::to_string(y)] = pixel.ToCOLORREF();
                }
            }
        }
        if (palette.count("0,4")) board.colors[EMPTY] = {palette.at("0,4"), palette.at("0,4")};
        // Include objects that can appear later through transformations.
        for (const auto& [id, tile] : tiles) {
            auto value = [&](const char* key, const std::string& fallback) {
                auto override = fields.find("[tiles]" + tile.key + key);
                return override == fields.end() ? fallback : override->second;
            };
            auto name = value("_name", tile.name);
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c){ return std::toupper(c); });
            int element = ElementFromString(name);
            if (!element && name.rfind("TEXT_",0) == 0) element = ElementFromString(name.substr(5));
            auto normal = palette.find(value("_colour",tile.color));
            auto active = palette.find(value("_activecolour",tile.active));
            if (element && normal != palette.end())
                board.colors[element] = {normal->second, active == palette.end() ? normal->second : active->second};
        }
    }
};

struct Reader {
    std::string bytes;
    size_t pos = 0;
    const unsigned char* take(size_t n) {
        if (n > bytes.size() - pos) throw std::runtime_error("Truncated map");
        pos += n;
        return reinterpret_cast<const unsigned char*>(bytes.data() + pos - n);
    }
    unsigned number(size_t n = 4) {
        auto p = take(n);
        unsigned value = 0;
        while (n) value = value * 256 + p[--n];
        return value;
    }
    void expect(const std::string& tag) {
        if (bytes.compare(pos, tag.size(), tag)) throw std::runtime_error("Unknown map format");
        take(tag.size());
    }
};

void Decode(const fs::path& path, Fields& fields, const Tiles& tiles, Inflate inflate, CampaignEntry& entry) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Missing .l file");
    Reader r{std::string(std::istreambuf_iterator<char>(file), {})};
    r.expect("ACHTUNG!\x05\x01MAP ");
    r.take(6);
    r.expect("LAYR");
    r.take(4);
    unsigned layers = r.number(2);
    if (!layers || layers > 32) throw std::runtime_error("Invalid layer count");
    auto& board = entry.board;
    std::vector<std::pair<int, std::string>> placements;
    std::set<std::string> words, missing;
    for (unsigned layer = 0; layer < layers; ++layer) {
        unsigned w = r.number(), h = r.number();
        if (w < 3 || h < 3 || w > 128 || h > 128 ||
            (layer && (board.width != w-2 || board.height != h-2)))
            throw std::runtime_error("Invalid map dimensions");
        board.width = w-2;
        board.height = h-2;
        r.take(32);
        unsigned blocks = r.number(1);
        r.expect("MAIN");
        unsigned length = r.number();
        std::vector<unsigned char> data(w*h*2);
        unsigned long size = static_cast<unsigned long>(data.size());
        if (inflate(data.data(), &size, r.take(length), length) || size != data.size())
            throw std::runtime_error("Invalid compressed layer");
        if (blocks == 2) {
            r.expect("DATA");
            r.take(5); // directions, unused by supported rules
            r.take(r.number());
        } else if (blocks != 1) throw std::runtime_error("Unknown layer data");

        for (unsigned i = 0; i < w*h; ++i) {
            int id = data[2*i] + 256*data[2*i+1];
            int x = i%w, y = i/w;
            if (!x || !y || x == w-1 || y == h-1) {
                if (id != 0 && id != 65535) throw std::runtime_error("Occupied map border");
                continue;
            }
            if (id == 65535) continue;
            if (!tiles.count(id)) throw std::runtime_error("Unknown tile " + std::to_string(id));
            auto& tile = tiles.at(id);
            auto overrideName = fields.find("[tiles]" + tile.key + "_name");
            auto name = overrideName == fields.end() ? tile.name : overrideName->second;
            if (name.empty() || name == "default") throw std::runtime_error("Unknown " + tile.key);
            if (name.rfind("text_", 0) == 0) words.insert(name.substr(5));
            placements.emplace_back((y-1)*board.width + x-1, name);
        }
    }
    for (auto [cell, name] : placements) {
        bool text = name.rfind("text_", 0) == 0;
        bool scenery = !text && !words.count(name);
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c){ return std::toupper(c); });
        int element = ElementFromString(name);
        if (scenery) {
            if (element && GetElementDef(element).type == TYPE_OBJECT)
                board.scenery.emplace_back(cell, element);
            continue;
        }
        if (text && !element) {
            name.erase(0, 5);
            element = ElementFromString(name);
            if (element < TEXT_IS) element = EMPTY;
        }
        if (element) board.objects.emplace_back(cell, element);
        else missing.insert(name);
    }
    for (auto& name : missing) entry.reason += (entry.reason.empty() ? "Needs " : ", ") + name;
    if (entry.reason.empty() && !words.count("you")) entry.reason = "No YOU word";
}
} // namespace

void LoadNounCatalog(const std::filesystem::path& gameFolder) {
    // Match actual object/word pairs. Type 0 alone also includes abstract
    // operands such as TEXT, EMPTY and LEVEL.
    std::ifstream file(gameFolder / "Data" / "Editor" / "editor_objectlist.lua");
    std::regex name(R"re(^\s*name\s*=\s*"([a-zA-Z0-9_]+)")re");
    std::smatch match;
    std::string line;
    std::set<std::string> names;
    while (std::getline(file,line))
        if (line.size()<256 && std::regex_search(line,match,name)) names.insert(match[1].str());
    RegisterPairs(names);
}

std::vector<CampaignEntry> ReadCampaign(const std::filesystem::path& gameFolder) {
    LoadNounCatalog(gameFolder);
    auto data = gameFolder / "Data";
    auto folder = data / "Worlds" / "baba";
    auto tiles = ReadTiles(data / "values.lua");
    std::set<std::string> defaults;
    for (const auto& [id,tile] : tiles) defaults.insert(tile.name);
    RegisterPairs(defaults);
    auto inflate = LoadInflater();
    std::map<std::string, Fields> puzzles;
    std::map<std::string, std::pair<std::string, int>> locations;
    for (auto& file : fs::directory_iterator(folder)) {
        if (file.path().extension() != ".ld") continue;
        auto fields = Metadata(file.path());
        if (fields["[general]leveltype"] != "1") {
            std::set<std::string> names;
            for (const auto& [id,tile] : tiles) {
                auto replacement=fields.find("[tiles]"+tile.key+"_name");
                names.insert(replacement==fields.end() ? tile.name : replacement->second);
            }
            RegisterPairs(names);
            puzzles[file.path().stem().string()] = std::move(fields);
            continue;
        }
        auto world = fields["[general]name"];
        bool hub = world == "map";
        for (auto& [key, id] : fields) {
            if (key.rfind("[levels]", 0) || key.substr(key.size()-4) != "file") continue;
            auto prefix = key.substr(0, key.size()-4);
            auto& num = fields[prefix+"number"];
            int n = -1;
            if (fields[prefix+"style"] == "0") std::from_chars(num.data(), num.data()+num.size(), n);
            if (!hub || !locations.count(id)) locations[id] = {hub ? "0. map" : world, n};
        }
    }
    std::vector<CampaignEntry> results;
    PaletteReader palettes;
    for (auto& [id, fields] : puzzles) {
        auto [world, number] = locations.count(id) ? locations.at(id) : std::make_pair(std::string("Other"), -1);
        CampaignEntry entry{world, id, "", number};
        entry.board.title = fields["[general]name"];
        try {
            Decode(folder / (id + ".l"), fields, tiles, inflate, entry);
            if (entry.reason.empty()) palettes.apply(data, fields, tiles, entry.board);
        } catch (const std::runtime_error& error) {
            entry.reason = error.what();
        }
        results.push_back(std::move(entry));
    }
    if (results.empty()) throw std::runtime_error("No campaign levels found.");
    std::sort(results.begin(), results.end(), [](auto& a, auto& b) {
        return std::tie(a.world,a.number,a.board.title) < std::tie(b.world,b.number,b.board.title);
    });
    return results;
}
