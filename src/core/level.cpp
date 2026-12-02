#include "level.h"
#include <cstdio>
#include <cstring>
#include "util.h"

using namespace std;

static const char* const kItemTokens[] = {
    "MASTER_KEY",
    "ENERGY_PACK_A",
    "ENERGY_PACK_B",
    "TOOLKIT",
    "CLUE_FOUR",
    "FUSE",
    "CAT",
    "PANEL",
    "LIFT_PASS",
    "PASSENGER",
    "MEDKIT",
    "ACCESS_CARD",
    "CLUE_TWO",
    "CLUE_SEVEN",
    "CABINET",
    "TRAIN_KEY",
    "CAT_CARRIER",
    "OBSERVATION_TOKEN",
};

static const ItemId kItemTokenIds[] = {
    IT_MASTER_KEY,
    IT_ENERGY_PACK_A,
    IT_ENERGY_PACK_B,
    IT_TOOLKIT,
    IT_CLUE_FOUR,
    IT_FUSE,
    IT_CAT,
    IT_PANEL,
    IT_LIFT_PASS,
    IT_PASSENGER,
    IT_MEDKIT,
    IT_ACCESS_CARD,
    IT_CLUE_TWO,
    IT_CLUE_SEVEN,
    IT_CABINET,
    IT_TRAIN_KEY,
    IT_CAT_CARRIER,
    IT_OBSERVATION_TOKEN,
};

static const int kItemTokenCount = (int)(sizeof(kItemTokens) / sizeof(kItemTokens[0])); // byte size of array / byte size of first element = number of elements in array

static void setError(char* error, int cap, const char* text) {  
    util::copyText(error, cap, text);    // error message as char array, capacity of error buffer, text to copy into error buffer
} // safely copies a loading error message into main()'s error buffer without overflowing.

// Reads the next valid data line, skipping empty lines and '#' comments
static bool nextDataLine(FILE* file, char* buffer, int cap) {
    while (fgets(buffer, cap, file) != nullptr) { // fgets(file get strig) reads a line from the file and stores it in buffer, returns nullptr on end of file or error
        util::trimInPlace(buffer);  // removes extra spaces, tabs or \n from start or end of buffer 
        if (buffer[0] == '\0' || buffer[0] == '#') { // checks first character for if its a comment or blank line
            continue;
        }
        return true; // for a valid line if its not blank or a comment
    }
    return false;
}
// loops to split text at each separator character and stores pointers to each piece in fields[].
static int splitFields(char* text, char separator, char* fields[], int maxFields) {
    int count = 0;
    fields[count++] = text;
    for (char* p = text; *p != '\0'; p++) {
        if (*p == separator) {
            *p = '\0';    // any separator character is replaced with a \0 
            if (count < maxFields) {
                fields[count] = p + 1;
            }
            count++;
        }
    }
    return count;
}

static bool parseRoomId(const char* text, int* floorIdx, int* roomIdx) { // reads letter+number floor/room pattern
    if (text == nullptr) return false;   // checks if text is null pointer and returns invalid if it is
    if (text[0] != 'F' || text[1] < '1' || text[1] > '5') return false;  // validation
    int floor = text[1] - '0'; // to convert char to int by subtrating '0' from the char value

    if (text[2] != '-' || text[3] != 'R') return false;
    if (text[4] < '1' || text[4] > '4' || text[5] != '\0') return false;
    int room = text[4] - '0';

    *floorIdx = floor - 1;   // convert to 0-based index
    *roomIdx = room - 1;
    return true;
}
// turns words into enum values from the enum words defined in level.h, and unknown words return errors
static bool parseLinkType(const char* text, LinkType* out) {
    if (util::equalsIgnoreCase(text, "DOOR")) *out = LINK_DOOR;
    else if (util::equalsIgnoreCase(text, "WINDOW")) *out = LINK_WINDOW;
    else if (util::equalsIgnoreCase(text, "STAIR")) *out = LINK_STAIR;
    else if (util::equalsIgnoreCase(text, "LOCKED")) *out = LINK_LOCKED;
    else if (util::equalsIgnoreCase(text, "LIFT1")) *out = LINK_LIFT1;
    else if (util::equalsIgnoreCase(text, "LIFT2")) *out = LINK_LIFT2;
    else if (util::equalsIgnoreCase(text, "WALL")) *out = LINK_WALL;
    else return false;
    return true;
}

// turns items into enum values and unknown words return errors
static bool parseItemClass(const char* text, ItemClass* out) {
    if (util::equalsIgnoreCase(text, "KEY")) *out = CLASS_KEY;
    else if (util::equalsIgnoreCase(text, "ENERGY")) *out = CLASS_ENERGY;
    else if (util::equalsIgnoreCase(text, "TIME")) *out = CLASS_TIME;
    else if (util::equalsIgnoreCase(text, "CLUE")) *out = CLASS_CLUE;
    else if (util::equalsIgnoreCase(text, "QUEST")) *out = CLASS_QUEST;
    else if (util::equalsIgnoreCase(text, "ENTITY")) *out = CLASS_ENTITY;
    else if (util::equalsIgnoreCase(text, "FIXED")) *out = CLASS_FIXED;
    else return false;
    return true;
}
// verifies a line starts with the expected keyword, skips spaces, and converts the text after it into an integer.
static bool parseIntAfter(const char* line, const char* keyword, int* value) {
    size_t len = strlen(keyword);  // counts letters 
    if (strncmp(line, keyword, len) != 0) return false;    // string n compare looks only at the characters equal to the length of the keyword, returns 0 if they are equal

    const char* cursor = line + len;          // helps skip the last checked string and move to the next
    while (*cursor == ' ' || *cursor == '\t') {        // skips spaces and tabs while moving to the next string/char
        cursor++;
    }
    return util::parseIntStrict(cursor, value);
}
// checks for a match between the text and the list of known item tokens, returning the corresponding enum value if found.
static bool itemIdFromToken(const char* text, ItemId* out) {
    for (int i = 0; i < kItemTokenCount; i++) {
        if (util::equalsIgnoreCase(text, kItemTokens[i])) {
            *out = kItemTokenIds[i];
            return true;
        }
    }
    return false;
}

static bool parseBuildingFile(FILE* file,      // FILE helps open in read mode, line by line and closes
                              char roomId[][cfg::kIdLen], char roomName[][cfg::kNameLen],
                              int roomFloor[], int roomSlot[], int roomGridRow[], int roomGridCol[],
                              int* roomCount,
                              int linkA[], int linkB[], LinkType linkType[], int* linkCount,
                              char itemCode[][cfg::kItemIdLen], char itemSymbol[], char itemName[][cfg::kNameLen],
                              int itemRoom[], ItemClass itemClass[], ItemId itemAs[], int itemValue[],
                              int* itemCount,
                              int grid[][cfg::kRoomsPerFloor],
                              char* error, int errorCap) {
    char line[cfg::kMaxLineLen]; // temp buffer to hold one line read from the file
    char* fields[8]; // holds pointers to split pieces of a line (split by '|' or spaces)
   
    for (int row = 0; row < cfg::kFloors; row++) {
        for (int col = 0; col < cfg::kRoomsPerFloor; col++) {
            grid[row][col] = -1;  // fills the entire map grip with -1 showing empty rooms 
        }
    }
    // for header: check file starts with VERSION 1 and ROOMS 20
    if (!nextDataLine(file, line, sizeof(line)) || strcmp(line, "VERSION 1") != 0) {
        setError(error, errorCap, "building.txt: expected 'VERSION 1'");
        return false;
    }

    int declaredRooms = 0;
    if (!nextDataLine(file, line, sizeof(line)) || !parseIntAfter(line, "ROOMS", &declaredRooms)) {
        setError(error, errorCap, "building.txt: bad ROOMS header");
        return false;
    }
    if (declaredRooms != cfg::kMaxRooms) {
        setError(error, errorCap, "building.txt: ROOMS must be 20");
        return false;
    }
    // for ROOMS: read all 20 room lines (ROOM id|name) and store in parallel arrays
    int perFloor[cfg::kFloors] = {0, 0, 0, 0, 0};   // tracks room count per floor to make sure each gets 4
    for (int i = 0; i < declaredRooms; i++) {
        if (!nextDataLine(file, line, sizeof(line))) {
            setError(error, errorCap, "building.txt: missing ROOM line");
            return false;
        }
        // must start with "ROOM " and split into 2 pieces around '|'
        if (strncmp(line, "ROOM ", 5) != 0 || splitFields(line + 5, '|', fields, 3) != 2) {     // string number compare checks first 5 characters of line to see if it matches "ROOM ", if not returns error, then splits the rest of the line into 2 pieces around the '|' character and stores them in fields[]
            setError(error, errorCap, "building.txt: ROOM needs id|name");
            return false;
        }
        // grabs the next index to store the room data, copies the id and name into the parallel arrays, trims whitespace, and parses the id into floor and slot indices.
        int idx = *roomCount;
        util::copyText(roomId[idx], cfg::kIdLen, fields[0]);
        util::trimInPlace(roomId[idx]);
        util::copyText(roomName[idx], cfg::kNameLen, fields[1]);
        util::trimInPlace(roomName[idx]);
        // turn "F3-R2" into 0-based floor (2) and room slot (1)
        int floorIdx = 0;
        int slotIdx = 0;
        if (!parseRoomId(roomId[idx], &floorIdx, &slotIdx)) {
            setError(error, errorCap, "building.txt: invalid room id");
            return false;
        }
        roomFloor[idx] = floorIdx;
        roomSlot[idx] = slotIdx;
        roomGridRow[idx] = -1; // not placed on the visual grid yet (empty for now)
        roomGridCol[idx] = -1;
        // make sure no two rooms share the same ID
        for (int r = 0; r < *roomCount; r++) {
            if (util::equalsIgnoreCase(roomId[r], roomId[idx])) {
                setError(error, errorCap, "building.txt: duplicate room id");
                return false;
            }
        }
        (*roomCount)++;
        perFloor[floorIdx]++;
    }
    // verify every floor ended up with 4 rooms
    for (int f = 0; f < cfg::kFloors; f++) {
        if (perFloor[f] != cfg::kRoomsPerFloor) {
            setError(error, errorCap, "building.txt: each floor needs 4 rooms");
            return false;
        }
    }
    // for LINKS read all connections between rooms (LINK roomA|roomB|type)
    int declaredLinks = 0;
    if (!nextDataLine(file, line, sizeof(line)) || !parseIntAfter(line, "LINKS", &declaredLinks)) {
        setError(error, errorCap, "building.txt: bad LINKS header");
        return false;
    }

    for (int i = 0; i < declaredLinks; i++) {
        if (!nextDataLine(file, line, sizeof(line))) {
            setError(error, errorCap, "building.txt: missing LINK line");
            return false;
        }
        if (strncmp(line, "LINK ", 5) != 0 || splitFields(line + 5, '|', fields, 4) != 3) {
            setError(error, errorCap, "building.txt: LINK needs a|b|type");
            return false;
        }
        // find array indexes of both rooms and turn link word into enum
        int a = findRoom(roomId, *roomCount, fields[0]);
        int b = findRoom(roomId, *roomCount, fields[1]);
        LinkType type = LINK_NONE;
        if (a < 0 || b < 0 || a == b || !parseLinkType(fields[2], &type)) {
            setError(error, errorCap, "building.txt: invalid LINK entry");
            return false;
        }
        if (*linkCount >= cfg::kMaxLinks) {
            setError(error, errorCap, "building.txt: too many links");
            return false;
        }
        linkA[*linkCount] = a;
        linkB[*linkCount] = b;
        linkType[*linkCount] = type;
        (*linkCount)++;
    }
    // for ITEMS: read all items and their starting rooms (ITEM id|symbol|name|room|class|value)
    int declaredItems = 0;
    if (!nextDataLine(file, line, sizeof(line)) || !parseIntAfter(line, "ITEMS", &declaredItems)) {
        setError(error, errorCap, "building.txt: bad ITEMS header");
        return false;
    }
    if (declaredItems != IT_COUNT) {
        setError(error, errorCap, "building.txt: ITEMS must match item count");
        return false;
    }

    bool seenItem[IT_COUNT] = {false}; // tracks already-loaded items to block duplicates
    for (int i = 0; i < declaredItems; i++) {
        if (!nextDataLine(file, line, sizeof(line))) {
            setError(error, errorCap, "building.txt: missing ITEM line");
            return false;
        }
        if (strncmp(line, "ITEM ", 5) != 0 || splitFields(line + 5, '|', fields, 7) != 6) {
            setError(error, errorCap, "building.txt: ITEM needs id|symbol|name|room|class|value");
            return false;
        }
        if (*itemCount >= cfg::kMaxItems) {
            setError(error, errorCap, "building.txt: too many items");
            return false;
        }
        int idx = *itemCount;
        util::copyText(itemCode[idx], cfg::kItemIdLen, fields[0]);
        util::trimInPlace(itemCode[idx]);
        util::trimInPlace(fields[1]);
        util::trimInPlace(fields[2]);
        util::trimInPlace(fields[3]);
        util::trimInPlace(fields[4]);
        util::trimInPlace(fields[5]);

        if (strlen(fields[1]) != 1) {
            setError(error, errorCap, "building.txt: item symbol must be 1 char");
            return false;
        }
        itemSymbol[idx] = fields[1][0];
        util::copyText(itemName[idx], cfg::kNameLen, fields[2]);
        itemRoom[idx] = findRoom(roomId, *roomCount, fields[3]); // converts room ID string to room index
        if (itemRoom[idx] < 0) {
            setError(error, errorCap, "building.txt: item room not found");
            return false;
        }
        if (!parseItemClass(fields[4], &itemClass[idx])) {
            setError(error, errorCap, "building.txt: unknown item class");
            return false;
        }
        if (!util::parseIntStrict(fields[5], &itemValue[idx])) {
            setError(error, errorCap, "building.txt: bad item value");
            return false;
        }
        // match item string code to its enum ID and make sure it isn't a duplicate
        ItemId as = IT_COUNT;
        if (!itemIdFromToken(itemCode[idx], &as) || seenItem[as]) {
            setError(error, errorCap, "building.txt: unknown or duplicate item id");
            return false;
        }
        seenItem[as] = true;
        itemAs[idx] = as;
        (*itemCount)++;
    }
    // for GRID read the 5x4 layout and link each room index to its (row, col) map cell
    if (!nextDataLine(file, line, sizeof(line)) || strcmp(line, "GRID") != 0) {
        setError(error, errorCap, "building.txt: missing GRID block");
        return false;
    }
    for (int row = 0; row < cfg::kFloors; row++) {
        if (!nextDataLine(file, line, sizeof(line))) {
            setError(error, errorCap, "building.txt: GRID needs 5 rows");
            return false;
        }
        if (util::splitTokens(line, fields, cfg::kRoomsPerFloor + 1) != cfg::kRoomsPerFloor) {
            setError(error, errorCap, "building.txt: GRID row needs 4 rooms");
            return false;
        }
        for (int col = 0; col < cfg::kRoomsPerFloor; col++) {
            int index = findRoom(roomId, *roomCount, fields[col]);
            if (index < 0 || roomGridRow[index] != -1) {
                setError(error, errorCap, "building.txt: bad GRID cell");
                return false;
            }
            roomGridRow[index] = row;
            roomGridCol[index] = col;
            grid[row][col] = index;
        }
    }
    // final check: make sure every single room got placed somewhere on the grid
    for (int i = 0; i < *roomCount; i++) {
        if (roomGridRow[i] < 0) {
            setError(error, errorCap, "building.txt: room missing from GRID");
            return false;
        }
    }
    return true;
}
// opens building.txt, calls parseBuildingFile to load everything, and resets counts if anything fails
bool loadBuildingMap(const char* path,
                     char roomId[][cfg::kIdLen], char roomName[][cfg::kNameLen],
                     int roomFloor[], int roomSlot[], int roomGridRow[], int roomGridCol[],
                     int* roomCount,
                     int linkA[], int linkB[], LinkType linkType[], int* linkCount,
                     char itemCode[][cfg::kItemIdLen], char itemSymbol[], char itemName[][cfg::kNameLen],
                     int itemRoom[], ItemClass itemClass[], ItemId itemAs[], int itemValue[],
                     int* itemCount,
                     int grid[][cfg::kRoomsPerFloor],
                     char* error, int errorCap) {
    // reset all counts to 0 before loading so we start fresh
    *roomCount = 0;
    *linkCount = 0;
    *itemCount = 0;
    if (error != nullptr && errorCap > 0) {
        error[0] = '\0'; // clear any old error message by making it an empty string
    }
    FILE* file = fopen(path, "r"); // open building.txt in read mode
    if (file == nullptr) {
        setError(error, errorCap, "building.txt: cannot open file");
        return false;
    }
    // parse the entire file into our parallel arrays
    bool ok = parseBuildingFile(file,
                                roomId, roomName, roomFloor, roomSlot, roomGridRow, roomGridCol,
                                roomCount,
                                linkA, linkB, linkType, linkCount,
                                itemCode, itemSymbol, itemName, itemRoom, itemClass, itemAs, itemValue,
                                itemCount,
                                grid,
                                error, errorCap);
    fclose(file); // always close the file so we don't leak file handles
    if (!ok) { // if parsing failed halfway through, wipe counts back to 0 so no half-loaded map stays in memory
        *roomCount = 0;
        *linkCount = 0;
        *itemCount = 0;
    }
    return ok;
}
// searches roomId[] for a room ID string (like "F1-R1") and returns its array index (-1 if not found)
int findRoom(const char roomId[][cfg::kIdLen], int roomCount, const char* id) {
    if (id == nullptr) return -1;
    for (int i = 0; i < roomCount; i++) {
        if (util::equalsIgnoreCase(roomId[i], id)) {
            return i; // found the room at index i
        }
    }
    return -1;  // no matching room ID found
}
// checks that the player's starting room index is actually inside valid array bounds (0 to roomCount - 1)
bool validateStartingRoom(int roomCount, int roomIndex) {
    return roomIndex >= 0 && roomIndex < roomCount;
}
// checks if two rooms (from & to) have a connection in either direction and returns its LinkType
LinkType findLink(const int linkA[], const int linkB[], const LinkType linkType[],
                  int linkCount, int from, int to) {
    for (int i = 0; i < linkCount; i++) {
        // links work both ways: A -> B is the same connection as B -> A
        if ((linkA[i] == from && linkB[i] == to) || (linkB[i] == from && linkA[i] == to)) {
            return linkType[i];
        }
    }
    return LINK_NONE; // rooms are not connected
}
// finds an item's array index using whatever the player typed: its code, full name, or 1-letter map symbol
int findItemDef(const char itemCode[][cfg::kItemIdLen], const char itemName[][cfg::kNameLen],
                const char itemSymbol[], int itemCount, const char* token) {
    if (token == nullptr) return -1;
    bool singleSymbol = (strlen(token) == 1);  // true if player typed a single char like 'K'
    for (int i = 0; i < itemCount; i++) {
        if (util::equalsIgnoreCase(itemCode[i], token) ||
            util::equalsIgnoreCase(itemName[i], token) ||
            (singleSymbol && itemSymbol[i] == token[0])) {
            return i;   // matched by code, name, or symbol
        }
    }
    return -1;   // item not found
}
// finds an item's array index by looking up its ItemId enum directly
int findItemById(const ItemId itemAs[], int itemCount, ItemId id) {
    for (int i = 0; i < itemCount; i++) {
        if (itemAs[i] == id) {
            return i;
        }
    }
    return -1;
}
// turns a LinkType enum back into a readable word so we can print it to the player
const char* linkTypeName(LinkType type) {
    switch (type) {
        case LINK_DOOR:   return "door";
        case LINK_WINDOW: return "window";
        case LINK_STAIR:  return "staircase";
        case LINK_LOCKED: return "locked door";
        case LINK_LIFT1:  return "lift 1";
        case LINK_LIFT2:  return "lift 2";
        case LINK_WALL:   return "solid wall";
        default:          return "no passage";
    }
}
// turns an ItemClass enum back into a readable category word for displaying item info
const char* itemClassName(ItemClass cls) {
    switch (cls) {
        case CLASS_KEY:    return "key";
        case CLASS_ENERGY: return "energy";
        case CLASS_TIME:   return "time";
        case CLASS_CLUE:   return "clue";
        case CLASS_QUEST:  return "quest";
        case CLASS_ENTITY: return "entity";
        case CLASS_FIXED:  return "fixed";
        default:           return "unknown";
    }
}
// builds a text string listing all exits from the current room (e.g. "Exits: F1-R2 (door), F2-R1 (staircase)")
void buildExitList(const char roomId[][cfg::kIdLen], const int linkA[], const int linkB[],
                   const LinkType linkType[], int linkCount, int room, char* out, int cap) {
    if (out == nullptr || cap <= 0) return;
    util::copyText(out, cap, "Exits:"); // start the output buffer with "Exits:"
    bool any = false;  // tracks whether we've added at least one exit (used to know when to put commas)
    for (int i = 0; i < linkCount; i++) {
        // check if the current room is on either end of link i, and grab the room on the other end
        int other = -1;
        if (linkA[i] == room) other = linkB[i];
        else if (linkB[i] == room) other = linkA[i];
        else continue;  // this link doesn't touch our current room, skip it

        if (any) {
            util::appendStr(out, cap, ",");   // add a comma before every exit after the first one
        }
        util::appendStr(out, cap, " ");
        util::appendStr(out, cap, roomId[other]);   // add connected room ID (e.g. "F1-R2")
        util::appendStr(out, cap, " (");
        util::appendStr(out, cap, linkTypeName(linkType[i]));   // add link type in brackets (e.g. "door")
        util::appendStr(out, cap, ")");
        any = true;
    }
    if (!any) {   // if the loop found 0 connected rooms, overwrite the buffer with "Exits: none"
        util::copyText(out, cap, "Exits: none");
    }
}