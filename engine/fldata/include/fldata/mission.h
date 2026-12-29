#pragma once

// Job board + mission logic.
//
// Data-driven fields (read-only retail tables, no asset copies in repo):
//   DATA/RANDOMMISSIONS/diff2money.ini
//     [Diff2Money] Diff2Money = <difficulty>, <money>
//   DATA/RANDOMMISSIONS/killablesolars.ini
//     [KillableSolar] nickname=<id> difficulty=<d>, <d2>
//
// Simplifications vs retail vignette system: offers are generated locally from
// those two tables instead of evaluating vignetteparams.ini nodes; only three
// contract templates exist (Bounty, Strike, Courier) with fixed kill counts
// (1, 2, 0); faction is attached by the caller for reputation effects.

#include <string>
#include <vector>

namespace fldata::mission {

enum Kind { Bounty = 0, Strike = 1, Courier = 2 };

struct RewardRow {
    float difficulty = 0.0f;
    long long money = 0;
};

struct KillableSolar {
    std::string nickname;
    int stringId = 0;   // OfferBribeResources display-name slot (329680 + stringId)
    float difficulty = 0.0f;
};

struct Offer {
    int id = 0;
    int kind = Bounty;
    std::string title;
    std::string description;
    std::string targetName;   // solar nickname for combat, base nick for courier
    std::string targetSystem;
    std::string targetBase;   // Courier destination base nickname
    int targetCount = 0;
    long long reward = 0;
    float difficulty = 0.0f;
    std::string faction;  // board base local_faction for reputation effects
};

struct State {
    bool active = false;
    int id = 0;
    int kind = Bounty;
    std::string title;
    std::string targetName;
    std::string system;
    std::string targetBase;
    int targetCount = 0;
    int progress = 0;
    long long reward = 0;
    int serial = 0;  // persisted offer-pool generation counter
    std::string faction;
};

std::vector<RewardRow> parseRewardTable(const std::string& diff2moneyIni);
std::vector<KillableSolar> parseKillableSolars(const std::string& killablesolarsIni);
long long moneyForDifficulty(const std::vector<RewardRow>& table, float difficulty);

// Deterministic offers for a board in `system`; destinations are base nicknames
// (excluding the board base itself).
std::vector<Offer> generateOffers(const std::vector<RewardRow>& table,
                                  const std::vector<KillableSolar>& solars,
                                  const std::vector<std::string>& destinations,
                                  const std::string& system, int serial, int count = 3);

bool accept(State& state, const Offer& offer);
bool reportKill(State& state, const std::string& victim);
bool arriveAtBase(State& state, const std::string& base);
bool isComplete(const State& state);
void abandon(State& state);
void clearCompleted(State& state);

}  // namespace fldata::mission
