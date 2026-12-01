#include "physics.h"
#include "config.h"
/* calculates the amt of energy or time a specific move costs
how much does an inspect/pickup/use cost 
and whether the player is alive after subtracting that move*/
void costForMove(LinkType type, int* costEnergy, int* costTime) { //defines energy and time costs
    if (type == LINK_WINDOW) {
        // using namespace config
        *costEnergy = cfg::kWindowEnergyCost; // energy-3 
        *costTime = cfg::kWindowTimeCost;    // window=time-2
    } else if (type == LINK_LIFT1 || type == LINK_LIFT2) {
        *costEnergy = cfg::kLiftEnergyCost; // energy-4
        *costTime = cfg::kLiftTimeCost; // time-3
    } else if (type == LINK_STAIR) {
        *costEnergy = cfg::kStairEnergyCost;  // energy-2 
        *costTime = cfg::kStairTimeCost;     // time-1
    } else {
        // Normal doors and locked doors cost the same
        *costEnergy = cfg::kDoorEnergyCost;   // energy-2 
        *costTime = cfg::kDoorTimeCost;       // time-1
    }
}
// time-1 and energy-1 for inspect, use and pickup
void costInspect(int* costEnergy, int* costTime) {
    *costEnergy = cfg::kInspectEnergyCost;          
    *costTime = cfg::kInspectTimeCost;               
}

void costPickup(int* costEnergy, int* costTime) {
    *costEnergy = cfg::kPickupEnergyCost;
    *costTime = cfg::kPickupTimeCost;
}

void costUse(int* costEnergy, int* costTime) {
    *costEnergy = cfg::kUseEnergyCost;
    *costTime = cfg::kUseTimeCost;
}

void applyCost(int* energy, int* time, int costEnergy, int costTime) {
    *energy -= costEnergy; // subtracting from already existing energy/time
    *time -= costTime;
}

void addEnergy(int* energy, int delta) {
    *energy += delta;
}

void addTime(int* time, int delta) {
    *time += delta;
}

void clampResources(int* energy, int* time) { // anything thatincreases time and resources above 100 would stop at 100
    if (*energy > cfg::kResourceCap) *energy = cfg::kResourceCap;
    if (*energy < 0) *energy = 0;

    if (*time > cfg::kResourceCap) *time = cfg::kResourceCap;
    if (*time < 0) *time = 0;
}

bool resolveDefeat(int* energy, int* time, bool* over, bool* victory) {
    clampResources(energy, time); // energy/time>0 over is set to false and if <0 over is set to true and game ends
    if (*over) {                  
        return true;
    }
    if (*energy <= 0 || *time <= 0) {
        *over = true;
        *victory = false;
    }
    return *over;
}