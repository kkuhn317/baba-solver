#include "definitions.h"
#include <vector>
#include <map>
#include <stdexcept>

// Internal Colors
const COLORREF C_WALL = RGB(111, 118, 131);
const COLORREF C_BABA = RGB(255, 255, 255);
const COLORREF C_ROCK = RGB(168, 111, 80);
const COLORREF C_FLAG = RGB(247, 216, 97);
const COLORREF C_TEXT_PINK = RGB(255, 68, 153);
const COLORREF C_TEXT_WHITE = RGB(255, 255, 255);
const COLORREF C_WATER = RGB(0, 119, 211);
const COLORREF C_DEFEAT = RGB(139, 0, 0);
const COLORREF C_LAVA = RGB(255, 140, 0);
const COLORREF C_TEXT_GREEN = RGB(0, 200, 0);
const COLORREF C_TEXT_HOT = RGB(255, 140, 0);
const COLORREF C_TEXT_MELT = RGB(100, 200, 255);

static ElementDef registry[ELEMENT_COUNT];
static std::map<std::string,int> byName;
static int nextObject = COG+1;
static bool initialized = false;

void InitRegistry() {
    if(initialized) return;
    
    // Defaults
    for(int i=0; i<ELEMENT_COUNT; i++) registry[i] = { i, "UNKNOWN", "?", TYPE_NONE, '.', RGB(255,0,255), false, 0, P_NONE };

    // Objects
    registry[EMPTY] = { EMPTY, "EMPTY", " ", TYPE_NONE, '.', 0, false, 0, P_NONE };
    registry[WALL]  = { WALL, "WALL", "WALL", TYPE_OBJECT, '#', C_WALL, false, TEXT_WALL, P_NONE };
    registry[BABA]  = { BABA, "BABA", "BABA", TYPE_OBJECT, 'B', C_BABA, false, TEXT_BABA, P_NONE };
    registry[FLAG]  = { FLAG, "FLAG", "FLAG", TYPE_OBJECT, 'F', C_FLAG, false, TEXT_FLAG, P_NONE };
    registry[ROCK]  = { ROCK, "ROCK", "ROCK", TYPE_OBJECT, 'R', C_ROCK, false, TEXT_ROCK, P_NONE };
    registry[WATER] = { WATER, "WATER", "WATER", TYPE_OBJECT, 'W', C_WATER, false, TEXT_WATER, P_NONE };
    registry[SKULL] = { SKULL, "SKULL", "SKULL", TYPE_OBJECT, 'S', C_DEFEAT, false, TEXT_SKULL, P_NONE };
    registry[LAVA]  = { LAVA, "LAVA", "LAVA", TYPE_OBJECT, 'L', C_LAVA, false, TEXT_LAVA, P_NONE };

    // Text Nouns
    registry[TEXT_BABA]  = { TEXT_BABA, "TEXT_BABA", "BABA", TYPE_TEXT_NOUN, 'b', C_TEXT_PINK, false, BABA, P_NONE };
    registry[TEXT_FLAG]  = { TEXT_FLAG, "TEXT_FLAG", "FLAG", TYPE_TEXT_NOUN, 'f', C_FLAG, false, FLAG, P_NONE };
    registry[TEXT_WALL]  = { TEXT_WALL, "TEXT_WALL", "WALL", TYPE_TEXT_NOUN, 'w', C_WALL, false, WALL, P_NONE };
    registry[TEXT_ROCK]  = { TEXT_ROCK, "TEXT_ROCK", "ROCK", TYPE_TEXT_NOUN, 'r', C_ROCK, false, ROCK, P_NONE };
    registry[TEXT_WATER] = { TEXT_WATER, "TEXT_WATER", "WATER", TYPE_TEXT_NOUN, 'a', C_WATER, false, WATER, P_NONE };
    registry[TEXT_SKULL] = { TEXT_SKULL, "TEXT_SKULL", "SKULL", TYPE_TEXT_NOUN, 'u', C_DEFEAT, false, SKULL, P_NONE };
    registry[TEXT_LAVA]  = { TEXT_LAVA, "TEXT_LAVA", "LAVA", TYPE_TEXT_NOUN, 'l', C_LAVA, false, LAVA, P_NONE };

    constexpr const char* names[] = {
        "ICE", "KEKE", "GRASS", "TILE", "CLOUD", "PILLAR", "ROSE", "FUNGUS",
        "STAR", "HAND", "FRUIT", "LOVE", "DOOR", "DUST", "GHOST", "TREE", "KEY",
        "BOX", "BELT", "FLOWER", "ME", "MOON", "FENCE", "HEDGE", "ORB", "BRICK",
        "STATUE", "LINE", "JELLY", "CRAB", "COG"
    };
    constexpr char symbols[] = "!$%()*+,-/0123456789:;<>?@ACDEGHIJKMNOPQTUVXYZ^_`cegjoqvxz{|}~";
    static_assert(sizeof(names)/sizeof(*names) == COG-ICE+1 && sizeof(symbols) > 2*(COG-ICE+1));
    static_assert(TEXT_COG-TEXT_ICE == COG-ICE);
    for (int obj = ICE; obj <= COG; ++obj) {
        int index = obj-ICE, word = TEXT_ICE+index;
        std::string name = names[index];
        COLORREF color = RGB(116 + index*79%136, 210 - index*37%100, 251 - index*61%140);
        if (obj == GRASS) color = RGB(89, 189, 80);
        registry[obj] = {obj, name, name, TYPE_OBJECT, symbols[2*index], color, false, word, P_NONE};
        registry[word] = {word, "TEXT_"+name, name, TYPE_TEXT_NOUN, symbols[2*index+1], color, false, obj, P_NONE};
    }

    // Text Operators
    registry[TEXT_AND] = { TEXT_AND, "AND", "AND", TYPE_TEXT_OP, '&', C_TEXT_WHITE, false, 0, P_NONE };
    registry[TEXT_IS] = { TEXT_IS, "IS", "IS", TYPE_TEXT_OP, 'i', C_TEXT_WHITE, false, 0, P_NONE };

    // Text Properties
    registry[TEXT_YOU]    = { TEXT_YOU, "YOU", "YOU", TYPE_TEXT_PROP, 'y', C_TEXT_PINK, true, 0, P_YOU };
    registry[TEXT_WIN]    = { TEXT_WIN, "WIN", "WIN", TYPE_TEXT_PROP, 'n', C_FLAG, true, 0, P_WIN };
    registry[TEXT_STOP]   = { TEXT_STOP, "STOP", "STOP", TYPE_TEXT_PROP, 's', C_TEXT_GREEN, true, 0, P_STOP };
    registry[TEXT_PUSH]   = { TEXT_PUSH, "PUSH", "PUSH", TYPE_TEXT_PROP, 'p', C_ROCK, true, 0, P_PUSH };
    registry[TEXT_SINK]   = { TEXT_SINK, "SINK", "SINK", TYPE_TEXT_PROP, 'k', C_WATER, true, 0, P_SINK };
    registry[TEXT_DEFEAT] = { TEXT_DEFEAT, "DEFEAT", "DEFEAT", TYPE_TEXT_PROP, 'd', C_DEFEAT, true, 0, P_DEFEAT };
    registry[TEXT_HOT]    = { TEXT_HOT, "HOT", "HOT", TYPE_TEXT_PROP, 'h', C_TEXT_HOT, true, 0, P_HOT };
    registry[TEXT_MELT]   = { TEXT_MELT, "MELT", "MELT", TYPE_TEXT_PROP, 'm', C_TEXT_MELT, true, 0, P_MELT };
    registry[TEXT_OPEN] = { TEXT_OPEN, "OPEN", "OPEN", TYPE_TEXT_PROP, '[', C_FLAG, true, 0, P_OPEN };
    registry[TEXT_SHUT] = { TEXT_SHUT, "SHUT", "SHUT", TYPE_TEXT_PROP, 't', C_ROCK, true, 0, P_SHUT };

    for (const auto& def : registry)
        if (def.type != TYPE_NONE) byName.emplace(def.name,def.id);
    initialized = true;
}

int RegisterNoun(const std::string& name) {
    InitRegistry();
    if (name.empty() || name=="EMPTY" || name=="ALL" || name=="TEXT" || name=="LEVEL" ||
        name.rfind("GROUP",0)==0 || name.rfind("TEXT_",0)==0 ||
        name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=std::string::npos)
        return EMPTY;
    auto existing = byName.find(name);
    if (existing != byName.end())
        return registry[existing->second].type == TYPE_OBJECT ? existing->second : EMPTY;
    if (nextObject >= TEXT_BABA) throw std::runtime_error("Too many object names in the tile catalog");
    int object = nextObject++, word = TEXT_BABA + object - 1;
    COLORREF color = RGB(100+object*53%145,110+object*31%145,90+object*73%155);
    registry[object] = {object,name,name,TYPE_OBJECT,0,color,false,word,P_NONE};
    registry[word] = {word,"TEXT_"+name,name,TYPE_TEXT_NOUN,0,color,false,object,P_NONE};
    byName.emplace(name,object);
    byName.emplace("TEXT_"+name,word);
    return object;
}

const ElementDef& GetElementDef(int e) {
    if(!initialized) InitRegistry();
    if(e < 0 || e >= ELEMENT_COUNT) return registry[0];
    return registry[e];
}

std::string GetElementName(int e) {
    return GetElementDef(e).name;
}

int ElementFromString(const std::string& name) {
    if(!initialized) InitRegistry();
    auto it = byName.find(name);
    return it == byName.end() ? EMPTY : it->second;
}

bool IsNoun(int e) { 
    return GetElementDef(e).type == TYPE_TEXT_NOUN; 
}

bool IsProperty(int e) { 
    return GetElementDef(e).type == TYPE_TEXT_PROP; 
}

int TextToElement(int textID) {
    const ElementDef& def = GetElementDef(textID);
    if (def.type == TYPE_TEXT_NOUN) return def.associatedId;
    return 0; 
}

PropFlags TextToProp(int textID) {
    const ElementDef& def = GetElementDef(textID);
    if (def.type == TYPE_TEXT_PROP) return def.propFlag;
    return P_NONE; 
}

char GetDefaultChar(int e) {
    return GetElementDef(e).symbol;
}
