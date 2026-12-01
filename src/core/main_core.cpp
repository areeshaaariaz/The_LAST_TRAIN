#include <cstdio>
#include <cstring>
#include <iostream>
#include <new>
#include "config.h"
#include "level.h"
#include "logger.h"
#include "simulator.h"
#include "state.h"
#include "viewer_iface.h"

using namespace std;

// Releases every table allocated at startup. Safe to call with partial or
// fully null sets, because delete[] accepts a null pointer.
static void freeMapStorage(char (*roomId)[cfg::kIdLen], char (*roomName)[cfg::kNameLen],
                           int* roomFloor, int* roomSlot, int* roomGridRow, int* roomGridCol,
                           int* linkA, int* linkB, LinkType* linkType,
                           char (*itemCode)[cfg::kItemIdLen], char* itemSymbol,
                           char (*itemName)[cfg::kNameLen], int* itemRoom,
                           ItemClass* itemClass, ItemId* itemAs, int* itemValue,
                           int (*grid)[cfg::kRoomsPerFloor]) {
    delete[] roomId;
    delete[] roomName;
    delete[] roomFloor;
    delete[] roomSlot;
    delete[] roomGridRow;
    delete[] roomGridCol;
    delete[] linkA;
    delete[] linkB;
    delete[] linkType;
    delete[] itemCode;
    delete[] itemSymbol;
    delete[] itemName;
    delete[] itemRoom;
    delete[] itemClass;
    delete[] itemAs;
    delete[] itemValue;
    delete[] grid;
}

int main(int argc, char** argv) {  // argc command line arguments, argv array of strings
    const char* scriptPath = nullptr;
    bool loadSave = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--load") == 0) {   // strcmp compares two strings and returns 0 if they are equal
            loadSave = true;
        } else if (argv[i][0] == '-') {
            cerr << "Unknown option: " << argv[i] << "\n";
            return 2;
        } else if (scriptPath == nullptr) {
            scriptPath = argv[i];
        } else {
            cerr << "Only one script path may be given.\n";
            return 2;
        }
    }

    viewer::printBanner();
    cout << "Your job: rescue the injured passenger and the cat, then board the last\n";
    cout << "train at F5-R2. Every action costs energy and time - both start at 100,\n";
    cout << "and if either one reaches 0 the night is over. Maximum score: "
         << cfg::kMaxScore << " points.\n";

    // The building map, stored as parallel arrays allocated once from the
    // capacities in config.h. Every table is released before main() returns.
    char (*roomId)[cfg::kIdLen] = new (std::nothrow) char[cfg::kMaxRooms][cfg::kIdLen];
    char (*roomName)[cfg::kNameLen] = new (std::nothrow) char[cfg::kMaxRooms][cfg::kNameLen];
    int* roomFloor = new (std::nothrow) int[cfg::kMaxRooms];
    int* roomSlot = new (std::nothrow) int[cfg::kMaxRooms];
    int* roomGridRow = new (std::nothrow) int[cfg::kMaxRooms];
    int* roomGridCol = new (std::nothrow) int[cfg::kMaxRooms];
    int roomCount = 0;

    int* linkA = new (std::nothrow) int[cfg::kMaxLinks];
    int* linkB = new (std::nothrow) int[cfg::kMaxLinks];
    LinkType* linkType = new (std::nothrow) LinkType[cfg::kMaxLinks];
    int linkCount = 0;

    char (*itemCode)[cfg::kItemIdLen] = new (std::nothrow) char[cfg::kMaxItems][cfg::kItemIdLen];
    char* itemSymbol = new (std::nothrow) char[cfg::kMaxItems];
    char (*itemName)[cfg::kNameLen] = new (std::nothrow) char[cfg::kMaxItems][cfg::kNameLen];
    int* itemRoom = new (std::nothrow) int[cfg::kMaxItems];
    ItemClass* itemClass = new (std::nothrow) ItemClass[cfg::kMaxItems];
    ItemId* itemAs = new (std::nothrow) ItemId[cfg::kMaxItems];
    int* itemValue = new (std::nothrow) int[cfg::kMaxItems];
    int itemCount = 0;

    int (*grid)[cfg::kRoomsPerFloor] =
        new (std::nothrow) int[cfg::kFloors][cfg::kRoomsPerFloor];

    if (roomId == nullptr || roomName == nullptr || roomFloor == nullptr ||
        roomSlot == nullptr || roomGridRow == nullptr || roomGridCol == nullptr ||
        linkA == nullptr || linkB == nullptr || linkType == nullptr ||
        itemCode == nullptr || itemSymbol == nullptr || itemName == nullptr ||
        itemRoom == nullptr || itemClass == nullptr || itemAs == nullptr ||
        itemValue == nullptr || grid == nullptr) {
        cerr << "Fatal: not enough memory to load the building.\n";
        freeMapStorage(roomId, roomName, roomFloor, roomSlot, roomGridRow, roomGridCol,
                       linkA, linkB, linkType, itemCode, itemSymbol, itemName, itemRoom,
                       itemClass, itemAs, itemValue, grid);
        return 2;
    }

    char error[256];
    if (!loadBuildingMap(cfg::kPathBuilding, roomId, roomName, roomFloor, roomSlot,
                         roomGridRow, roomGridCol, &roomCount, linkA, linkB, linkType,
                         &linkCount, itemCode, itemSymbol, itemName, itemRoom, itemClass,
                         itemAs, itemValue, &itemCount, grid, error, (int)sizeof(error))) {
        cerr << "Fatal: " << error << "\n";
        freeMapStorage(roomId, roomName, roomFloor, roomSlot, roomGridRow, roomGridCol,
                       linkA, linkB, linkType, itemCode, itemSymbol, itemName, itemRoom,
                       itemClass, itemAs, itemValue, grid);
        return 2;
    }

    int startRoom = findRoom(roomId, roomCount, "F1-R1");
    if (!validateStartingRoom(roomCount, startRoom)) {
        startRoom = 0;
    }

    // The game state, stored as plain variables plus one bool array.
    int energy = cfg::kStartEnergy;
    int time = cfg::kStartTime;
    int score = 0;
    int room = startRoom;
    int emergencyTrips = cfg::kStartEmergencyTrips;
    int turn = 0;
    bool clueFour = false;
    bool clueTwo = false;
    bool clueSeven = false;
    bool fuseInstalled = false;
    bool cabinetUnlocked = false;
    bool passengerRescued = false;
    bool catSecured = false;
    bool trainBoarded = false;
    bool itemTaken[IT_COUNT] = {};
    bool over = false;
    bool victory = false;

    logger::resetAudit();

    const char* statePath = loadSave ? cfg::kPathSaveGame : cfg::kPathInitialState;
    if (logger::loadGameStateFromFile(&energy, &time, &score, &room, &turn, &emergencyTrips,
                                      &fuseInstalled, &cabinetUnlocked, &passengerRescued,
                                      &catSecured, &trainBoarded, &clueFour, &clueTwo,
                                      &clueSeven, itemTaken, &over, &victory,
                                      roomId, roomCount, itemCode, itemName, itemSymbol,
                                      itemAs, itemCount, statePath, error, (int)sizeof(error))) {
        cout << "State loaded from " << statePath << "\n";
    } else {
        cerr << "Warning: " << error << "\n";
        cerr << "Starting with built-in defaults.\n";
    }

    FILE* input = stdin;
    bool echoCommands = false;
    if (scriptPath != nullptr) {
        input = fopen(scriptPath, "r");
        if (input == nullptr) {
            cerr << "Fatal: cannot open script " << scriptPath << "\n";
            freeMapStorage(roomId, roomName, roomFloor, roomSlot, roomGridRow, roomGridCol,
                           linkA, linkB, linkType, itemCode, itemSymbol, itemName, itemRoom,
                           itemClass, itemAs, itemValue, grid);
            return 2;
        }
        echoCommands = true;
    }

    int exitCode = simulator::runSimulation(&energy, &time, &score, &room, &emergencyTrips, &turn,
                                            itemTaken, &clueFour, &clueTwo, &clueSeven,
                                            &fuseInstalled, &cabinetUnlocked, &passengerRescued,
                                            &catSecured, &trainBoarded, &over, &victory,
                                            roomId, roomName, roomFloor, linkA, linkB, linkType,
                                            linkCount, roomCount, itemCode, itemSymbol, itemName,
                                            itemRoom, itemClass, itemAs, itemValue, itemCount,
                                            grid, input, echoCommands);

    if (input != stdin) {
        fclose(input);
    }
    freeMapStorage(roomId, roomName, roomFloor, roomSlot, roomGridRow, roomGridCol,
                   linkA, linkB, linkType, itemCode, itemSymbol, itemName, itemRoom,
                   itemClass, itemAs, itemValue, grid);
    return exitCode;
}