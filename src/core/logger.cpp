#include "logger.h"
#include <cstring>
#include <fstream>
#include <iomanip>
#include "util.h"

using namespace std;
// private 2D char array that stores the player's action log (audit trail) in memory
static char g_audit[cfg::kMaxAuditLines][cfg::kAuditLineLen];
static int g_auditCount = 0; // tracks how many action lines are currently saved in g_audit

// reads lines from file one by one, skipping empty lines and '#' comments until it finds real data
static bool readDataLine(ifstream& file, char* buffer, int cap) {
    while (file.getline(buffer, cap)) {
        util::trimInPlace(buffer); // remove spaces/tabs at start and end of the line
        if (buffer[0] == '\0' || buffer[0] == '#') {
            continue;  // skip blank lines and comment lines
        }
        return true;  // found a valid data line
    }
    return false;     // reached end of file
}
// formats and writes one checkbox line to the summary report (e.g. "[x] Master Key collected +10")
static void writeObjective(ofstream& file, bool done, const char* label, int points) {
    file << "[" << (done ? 'x' : ' ') << "] "
         << left << setw(44) << label  // aligns all "+points" columns neatly at 44 chars wide
         << " +" << (done ? points : 0) << "\n";
}
// converts text to an integer AND verifies it falls within [minValue, maxValue] so corrupted saves fail safely
static bool parseRange(const char* value, int minValue, int maxValue, int* out) {
    int parsed = 0;
    if (!util::parseIntStrict(value, &parsed) || parsed < minValue || parsed > maxValue) {
        return false; // not a valid number or out of allowed range
    }
    *out = parsed;
    return true;
}
// clears the action log at the start of a new or loaded game
void logger::resetAudit() {
    g_auditCount = 0;
}
// adds one action sentence to the audit log if there is still room in g_audit
void logger::addAudit(const char* text) {
    if (text == nullptr || g_auditCount >= cfg::kMaxAuditLines) return;
    util::copyText(g_audit[g_auditCount], cfg::kAuditLineLen, text);
    g_auditCount++;
}
// returns how many log lines are currently recorded
int logger::auditCount() {
    return g_auditCount;
}
// returns one log line by index (returns empty string if index is out of bounds)
const char* logger::auditLine(int index) {
    if (index < 0 || index >= g_auditCount) return "";
    return g_audit[index];
}
// saves the entire current game state (stats, flags, and taken items) into a plain-text save file
bool logger::saveGameStateToFile(int energy, int time, int score, int room, int turn,
                                 int emergencyTrips,
                                 bool fuseInstalled, bool cabinetUnlocked, bool passengerRescued,
                                 bool catSecured, bool trainBoarded,
                                 const bool itemTaken[],
                                 const char roomId[][cfg::kIdLen],
                                 const char itemCode[][cfg::kItemIdLen],
                                 const ItemId itemAs[], int itemCount,
                                 const char* path, char* error, int errorCap) {
    ofstream file(path);   // open save file for writing
    if (!file.is_open()) {
        util::copyText(error, errorCap, "Cannot open file for writing: ");
        util::appendStr(error, errorCap, path);
        return false;
    }
    // write every game variable as a simple "KEY VALUE" line
    file << "VERSION 1\n";
    file << "TURN " << turn << "\n";
    file << "ROOM " << roomId[room] << "\n";    // save readable room ID (like "F1-R1") instead of raw array index
    file << "ENERGY " << energy << "\n";
    file << "TIME " << time << "\n";
    file << "SCORE " << score << "\n";
    file << "TRIPS " << emergencyTrips << "\n";
    // booleans are written as 1 or 0 so they are easy to read back
    file << "FUSE_INSTALLED " << (fuseInstalled ? 1 : 0) << "\n";
    file << "CABINET_OPEN " << (cabinetUnlocked ? 1 : 0) << "\n";
    file << "PASSENGER_RESCUED " << (passengerRescued ? 1 : 0) << "\n";
    file << "CAT_SECURED " << (catSecured ? 1 : 0) << "\n";
    file << "TRAIN_BOARDED " << (trainBoarded ? 1 : 0) << "\n";
    // write all collected item codes separated by commas (or "-" if none collected yet)
    file << "TAKEN";
    bool any = false;
    for (int i = 0; i < itemCount; i++) {
        if (itemTaken[itemAs[i]]) {
            file << (any ? "," : " ") << itemCode[i]; // space before first item, comma before the rest
            any = true;
        }
    }
    if (!any) {
        file << " -";
    }
    file << "\n";

    if (file.fail()) {
        util::copyText(error, errorCap, "Error while writing: ");
        util::appendStr(error, errorCap, path);
        return false;
    }
    file.close();
    return true;
}
// reads a save file into temporary variables first, validates everything, and only updates the live game if 100% valid
bool logger::loadGameStateFromFile(int* energy, int* time, int* score, int* room, int* turn,
                                   int* emergencyTrips,
                                   bool* fuseInstalled, bool* cabinetUnlocked, bool* passengerRescued,
                                   bool* catSecured, bool* trainBoarded,
                                   bool* clueFour, bool* clueTwo, bool* clueSeven,
                                   bool itemTaken[], bool* over, bool* victory,
                                   const char roomId[][cfg::kIdLen], int roomCount,
                                   const char itemCode[][cfg::kItemIdLen],
                                   const char itemName[][cfg::kNameLen],
                                   const char itemSymbol[], const ItemId itemAs[], int itemCount,
                                   const char* path, char* error, int errorCap) {
    ifstream file(path);
    if (!file.is_open()) {
        util::copyText(error, errorCap, "Cannot open file for reading: ");
        util::appendStr(error, errorCap, path);
        return false;
    }
    // temporary ("t...") variables hold loaded values so a broken save file never corrupts the live game
    int tEnergy = 0;
    int tTime = 0;
    int tScore = 0;
    int tRoom = -1;
    int tTurn = 0;
    int tTrips = cfg::kStartEmergencyTrips;
    bool tFuse = false;
    bool tCabinet = false;
    bool tPassenger = false;
    bool tCat = false;
    bool tBoarded = false;
    bool tItemTaken[IT_COUNT] = {false};
    // checklist flags making sure every single required line actually appeared in the save file
    bool seenRoom = false, seenEnergy = false, seenTime = false;
    bool seenScore = false, seenTurn = false, seenTrips = false;
    bool seenFuse = false, seenCabinet = false, seenPassenger = false;
    bool seenCat = false, seenBoarded = false, seenTaken = false;
    bool ok = true;
    char reason[96] = "malformed state file";
    char line[cfg::kMaxLineLen];
    while (ok && readDataLine(file, line, sizeof(line))) {
        // split "KEY VALUE" at the first space by replacing that space with '\0' (end-of-string)
        char* value = line;
        while (*value != '\0' && *value != ' ') {
            value++;   // walk forward until the first space
        }
        if (*value == ' ') {
            *value = '\0';// chops the line in two: 'line' is now just the KEY
            value++;   // 'value' now points right at the start of VALUE
            util::trimInPlace(value);
        }

        const char* key = line;
        char* val = value;
        // match each key name and validate its value is within legal game limits
        if (strcmp(key, "VERSION") == 0) {
            if (strcmp(val, "1") != 0) {
                ok = false;
                util::copyText(reason, sizeof(reason), "unsupported VERSION");
            }
        } else if (strcmp(key, "TURN") == 0) {
            ok = parseRange(val, 0, 100000, &tTurn);
            seenTurn = ok;
        } else if (strcmp(key, "ROOM") == 0) {
            int found = findRoom(roomId, roomCount, val);  // turn saved room ID back into array index
            if (found < 0) {
                ok = false;
                util::copyText(reason, sizeof(reason), "unknown ROOM id");
            } else {
                tRoom = found;
                seenRoom = true;
            }
        } else if (strcmp(key, "ENERGY") == 0) {
            ok = parseRange(val, 0, cfg::kResourceCap, &tEnergy);
            seenEnergy = ok;
        } else if (strcmp(key, "TIME") == 0) {
            ok = parseRange(val, 0, cfg::kResourceCap, &tTime);
            seenTime = ok;
        } else if (strcmp(key, "SCORE") == 0) {
            ok = parseRange(val, 0, cfg::kMaxScore, &tScore);
            seenScore = ok;
        } else if (strcmp(key, "TRIPS") == 0) {
            ok = parseRange(val, 0, cfg::kStartEmergencyTrips, &tTrips);
            seenTrips = ok;
        } else if (strcmp(key, "FUSE_INSTALLED") == 0) {
            int flag = 0;
            ok = parseRange(val, 0, 1, &flag);
            tFuse = (flag != 0);
            seenFuse = ok;
        } else if (strcmp(key, "CABINET_OPEN") == 0) {
            int flag = 0;
            ok = parseRange(val, 0, 1, &flag);
            tCabinet = (flag != 0);
            seenCabinet = ok;
        } else if (strcmp(key, "PASSENGER_RESCUED") == 0) {
            int flag = 0;
            ok = parseRange(val, 0, 1, &flag);
            tPassenger = (flag != 0);
            seenPassenger = ok;
        } else if (strcmp(key, "CAT_SECURED") == 0) {
            int flag = 0;
            ok = parseRange(val, 0, 1, &flag);
            tCat = (flag != 0);
            seenCat = ok;
        } else if (strcmp(key, "TRAIN_BOARDED") == 0) {
            int flag = 0;
            ok = parseRange(val, 0, 1, &flag);
            tBoarded = (flag != 0);
            seenBoarded = ok;
        } else if (strcmp(key, "TAKEN") == 0) {
            seenTaken = true;
            // walk through comma-separated item codes (e.g. "MASTER_KEY,CLUE_4") one by one
            char* cursor = val;
            while (ok && *cursor != '\0') {
                char* comma = strchr(cursor, ','); // find the next comma
                if (comma != nullptr) *comma = '\0';  // temporarily cut string at comma so cursor holds 1 item
                util::trimInPlace(cursor);

                if (*cursor != '\0' && strcmp(cursor, "-") != 0) {
                    int index = findItemDef(itemCode, itemName, itemSymbol, itemCount, cursor);
                    if (index < 0) {
                        ok = false;
                        util::copyText(reason, sizeof(reason), "unknown item in TAKEN");
                    } else {
                        tItemTaken[itemAs[index]] = true;  // mark item as collected
                    }
                }
                if (comma == nullptr) break;  // no more commas left, finished reading TAKEN list
                cursor = comma + 1;    // jump just past the comma to the next item
            }
        } else {
            ok = false;
            util::copyText(reason, sizeof(reason), "unknown key in state file");
        }
    }
    file.close();
    // verify none of the 12 required keys were missing from the file
    if (ok && !(seenRoom && seenEnergy && seenTime && seenScore && seenTurn && seenTrips &&
                seenFuse && seenCabinet && seenPassenger && seenCat && seenBoarded && seenTaken)) {
        ok = false;
        util::copyText(reason, sizeof(reason), "missing required keys");
    }
    // if anything failed, format "path: reason" into error and leave live game untouched
    if (!ok) {
        util::copyText(error, errorCap, path);
        util::appendStr(error, errorCap, ": ");
        util::appendStr(error, errorCap, reason);
        return false;
    }
    // derive clue flags and win/loss flags directly from the loaded items and stats
    bool tClueFour = tItemTaken[IT_CLUE_FOUR];
    bool tClueTwo = tItemTaken[IT_CLUE_TWO];
    bool tClueSeven = tItemTaken[IT_CLUE_SEVEN];
    bool tOver = false;
    bool tVictory = false;
    if (tBoarded) {
        tOver = true;
        tVictory = true;
    } else if (tEnergy <= 0 || tTime <= 0) {
        tOver = true;
        tVictory = false;
    }
    // everything validated cleanly—now copy all temporary values into the live game pointers
    *energy = tEnergy;
    *time = tTime;
    *score = tScore;
    *room = tRoom;
    *turn = tTurn;
    *emergencyTrips = tTrips;
    *fuseInstalled = tFuse;
    *cabinetUnlocked = tCabinet;
    *passengerRescued = tPassenger;
    *catSecured = tCat;
    *trainBoarded = tBoarded;
    *clueFour = tClueFour;
    *clueTwo = tClueTwo;
    *clueSeven = tClueSeven;
    for (int i = 0; i < IT_COUNT; i++) {
        itemTaken[i] = tItemTaken[i];
    }
    *over = tOver;
    *victory = tVictory;
    return true;
}
// generates a readable end-of-game summary report file with final stats, objective checklist, and audit trail
bool logger::writeGameSummaryReport(int energy, int time, int score, int room, int turn,
                                    bool fuseInstalled, bool cabinetUnlocked, bool passengerRescued,
                                    bool catSecured, bool trainBoarded, bool victory,
                                    bool clueFour, bool clueTwo, bool clueSeven,
                                    const bool itemTaken[],
                                    const char roomId[][cfg::kIdLen],
                                    const char roomName[][cfg::kNameLen],
                                    const char* result, const char* path,
                                    char* error, int errorCap) {
    ofstream file(path);
    if (!file.is_open()) {
        util::copyText(error, errorCap, "Cannot open file for writing: ");
        util::appendStr(error, errorCap, path);
        return false;
    }

    char clues[16];
    formatClueCode(clueFour, clueTwo, clueSeven, clues, (int)sizeof(clues));
    // write header and final player stats
    file << "THE LAST TRAIN: SESSION SUMMARY\n";
    file << "Result       : " << result << "\n";
    file << "Turn count   : " << turn << "\n";
    file << "Final room   : " << roomId[room] << " (" << roomName[room] << ")\n";
    file << "Energy       : " << energy << " / " << cfg::kResourceCap << "\n";
    file << "Time         : " << time << " / " << cfg::kResourceCap << "\n";
    file << "Final score  : " << score << " / " << cfg::kMaxScore << "\n";
    file << "Cabinet code : " << clues << " (" << (cabinetUnlocked ? "unlocked" : "locked") << ")\n";
    // write all 12 mission objectives with [x] or [ ] and points earned
    file << "\nOBJECTIVE CHECKLIST\n\n";
    writeObjective(file, itemTaken[IT_MASTER_KEY], "Master Key collected", cfg::kScoreMasterKey);
    writeObjective(file, clueFour, "Clue digit 4 found", cfg::kScoreClue);
    writeObjective(file, clueTwo, "Clue digit 2 found", cfg::kScoreClue);
    writeObjective(file, clueSeven, "Clue digit 7 found", cfg::kScoreClue);
    writeObjective(file, cabinetUnlocked, "Security cabinet unlocked (427)", cfg::kScoreCabinet);
    writeObjective(file, itemTaken[IT_TRAIN_KEY], "Train Key acquired", cfg::kScoreTrainKey);
    writeObjective(file, passengerRescued, "Injured passenger rescued", cfg::kScorePassenger);
    writeObjective(file, catSecured, "Cat secured in carrier", cfg::kScoreCat);
    writeObjective(file, fuseInstalled, "Fuse installed at Control Panel", cfg::kScoreFuse);
    writeObjective(file, itemTaken[IT_LIFT_PASS], "Lift Pass collected", cfg::kScoreLiftPass);
    writeObjective(file, trainBoarded, "Train prepared and boarded", cfg::kScoreTrain);
    writeObjective(file, victory, "Full mission victory bonus", cfg::kScoreVictoryBonus);
    // write the numbered step-by-step audit trail stored in g_audit[]
    file << "\nAUDIT TRAIL\n\n";
    if (g_auditCount == 0) {
        file << "(no actions recorded)\n";
    }
    for (int i = 0; i < g_auditCount; i++) {
        if (i + 1 < 10) file << "0";  // pad single digits as 01, 02, ... 09 for neat alignment
        file << (i + 1) << ". " << g_audit[i] << "\n";
    }
    file << "\nEND OF REPORT\n";

    file.close();
    return true;
}