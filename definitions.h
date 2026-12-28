#ifndef DEFINITIONS_H
#define DEFINITIONS_H

#include <string>
#include <windows.h>

// --- ENTITY DEFINITIONS ---
enum Element {
    EMPTY = 0, WALL = 1, BABA = 2, ROCK = 3, FLAG = 4, WATER = 5, SKULL = 6, LAVA = 7,
    // Additional campaign objects are registered in matching object/word order.
    ICE, KEKE, GRASS, TILE, CLOUD, PILLAR, ROSE, FUNGUS, STAR, HAND, FRUIT, LOVE,
    DOOR, DUST, GHOST, TREE, KEY, BOX, BELT, FLOWER, ME, MOON, FENCE, HEDGE,
    ORB, BRICK, STATUE, LINE, JELLY, CRAB, COG,
    // Keep all physical objects below the text range, including imported pairs.
    TEXT_BABA = 256, TEXT_ROCK, TEXT_FLAG, TEXT_WALL, TEXT_WATER, TEXT_SKULL, TEXT_LAVA,
    TEXT_ICE, TEXT_KEKE, TEXT_GRASS, TEXT_TILE, TEXT_CLOUD, TEXT_PILLAR, TEXT_ROSE,
    TEXT_FUNGUS, TEXT_STAR, TEXT_HAND, TEXT_FRUIT, TEXT_LOVE, TEXT_DOOR, TEXT_DUST,
    TEXT_GHOST, TEXT_TREE, TEXT_KEY, TEXT_BOX, TEXT_BELT, TEXT_FLOWER, TEXT_ME,
    TEXT_MOON, TEXT_FENCE, TEXT_HEDGE, TEXT_ORB, TEXT_BRICK, TEXT_STATUE, TEXT_LINE,
    TEXT_JELLY, TEXT_CRAB, TEXT_COG,
    TEXT_IS = 2*TEXT_BABA, TEXT_YOU, TEXT_PUSH, TEXT_WIN, TEXT_STOP, TEXT_SINK, TEXT_DEFEAT,
    TEXT_HOT, TEXT_MELT, TEXT_AND, TEXT_OPEN, TEXT_SHUT, ELEMENT_COUNT
};

// Properties bitmask
enum PropFlags { P_NONE = 0, P_YOU = 1, P_PUSH = 2, P_STOP = 4, P_WIN = 8, P_SINK = 16,
    P_DEFEAT = 32, P_HOT = 64, P_MELT = 128, P_OPEN = 256, P_SHUT = 512 };

enum ElementType {
    TYPE_NONE,
    TYPE_OBJECT,
    TYPE_TEXT_NOUN,
    TYPE_TEXT_PROP,
    TYPE_TEXT_OP
};

struct ElementDef {
    int id;
    std::string name;       // Internal name (e.g. "TEXT_BABA")
    std::string displayText;// Display text (e.g. "BABA")
    ElementType type;
    char symbol;            // For level serialization
    
    COLORREF color;         // Main color
    bool textHasBg;         // If true, text uses color as BG and black text. If false, text is color and BG is transparent.
    
    int associatedId;       // Object <-> Text ID mapping
    PropFlags propFlag;     // For properties
};

const ElementDef& GetElementDef(int e);
int RegisterNoun(const std::string& name);

// --- HELPER FUNCTIONS ---
std::string GetElementName(int e);
int ElementFromString(const std::string& name);
bool IsNoun(int e);
bool IsProperty(int e);
int TextToElement(int textID);
PropFlags TextToProp(int textID);
char GetDefaultChar(int e);

#endif
