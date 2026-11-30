#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/inventory.h"
#include "mm6r/rules/item_generation.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// The numbers of the creation of a party (08), the `partyCreation` object of
// a rules file: what the screen starts with and the bounds of the points.
struct PartyCreationRules {
    int bonusPoints = 0; // to spend among the four
    int belowStart = 0;  // a statistic goes down to its start less this
    int maximum = 0;     // and up to this
    int picks = 0;       // skills each picks among those offered to its class
    struct Default {
        std::string classKey;
        int face = 0;
        int nameText = 0; // GLOBAL.TXT
    };
    std::vector<Default> party;          // the four the screen starts with
    std::vector<std::string> faces;      // the sets of face pictures (icons.lod <set>01 ...), by face
    int womenFrom = 0;                   // the first of them that is a woman's
    std::vector<std::string> classIcons; // the icon of each class line (icons.lod), in the order of classes
    std::array<int, 2> ages{};           // a made character's age, least and most
    std::array<int, 2> experience{};     // its experience, least and most
    // The spell (its number) a made character knows of each magic skill it
    // has, by the skill's key: the first of its school (read from the exe).
    std::vector<std::pair<std::string, std::size_t>> firstSpells;
    // Quick Start (read from the exe): the statistics each of the four has,
    // its points spent, and the skills it picks, by key.
    struct Quick {
        Statistics statistics{};
        std::vector<std::string> picks;
    };
    std::vector<Quick> quickStart;
    // What a new party starts with (read from the exe; `startItems`): each
    // a random item of treasure level `ringLevel` of the equip stat
    // `ringEquipStat` (a ring) in the first cell of its bag; a party made on
    // the screen wears `createdWears`; for each skill it has, in the order of
    // the skills, each gets the items of `bySkill`, one of the choices of
    // each, which Quick Start wears where they are worn and a made party
    // carries; the first also carries `leader`. All identified.
    struct StartItems {
        int ringLevel = 0;
        std::string ringEquipStat;
        std::vector<std::int32_t> createdWears;
        std::vector<std::pair<std::string, std::vector<std::vector<std::int32_t>>>> bySkill;
        std::vector<std::int32_t> leader;
    };
    StartItems startItems;
};

// Reads `partyCreation` from the text of a rules file. `source` names it in errors.
[[nodiscard]] core::Result<PartyCreationRules> parsePartyCreation(std::string_view json,
                                                                  std::string_view source);

// One of the four on the creation screen.
struct CreationCharacter {
    std::size_t classLine = 0;
    int face = 0;
    std::string name;
    Statistics statistics{};
    std::vector<int> picks; // skills picked (index of CharacterRules::skills), -1 not yet
    bool named = false;     // its name was typed
};

// The party being created (08): each character starts with its class's
// statistics and two skills, a pool of points to spend one a point between
// the start less `belowStart` and `maximum`, and skills to pick among those
// offered to the class.
class PartyCreation {
public:
    PartyCreation(const CharacterRules& rules, const PartyCreationRules& creation,
                  std::vector<std::string> names);

    [[nodiscard]] const std::array<CreationCharacter, 4>& characters() const noexcept { return m_characters; }
    [[nodiscard]] int pool() const noexcept { return m_pool; }

    // Raise or lower a statistic by one; false if the bound or the pool stops it.
    bool raise(std::size_t character, Statistic statistic);
    bool lower(std::size_t character, Statistic statistic);
    // Gives `character` the class of `line`: its statistics back to that
    // class's start (the points they took back to the pool) and no picks.
    void setClass(std::size_t character, std::size_t line);
    // Gives `character` a face; one whose name was not typed is named anew by
    // `name`, asked for the sex of the face (0 a man, 1 a woman; read from the exe).
    void setFace(std::size_t character, int face, const std::function<std::string(int sex)>& name = {});
    // Names `character` as typed; kept through other faces from then on.
    void setName(std::size_t character, std::string name);
    [[nodiscard]] int sexOf(int face) const noexcept;
    // Picks a skill offered to the class into the first free pick; false if
    // it is not offered, already the character's, or no pick is free. The
    // picks stand in the order of the skills, the free ones last (the exe's).
    bool pick(std::size_t character, std::size_t skill);
    // Lets the pick `slot` go.
    void unpick(std::size_t character, std::size_t slot);
    // Gives `character` the statistics `statistics` as they are, the points
    // they take or give back from the pool (Quick Start).
    void setStatistics(std::size_t character, const Statistics& statistics);

    // The skills `character` starts with (its class's) and those offered.
    [[nodiscard]] std::vector<std::size_t> startSkills(std::size_t character) const;
    [[nodiscard]] std::vector<std::size_t> offeredSkills(std::size_t character) const;

    // Whether the party can start: no points left and every pick made.
    [[nodiscard]] bool ready() const noexcept;

    // The party's characters, at level 1 with their skills at 1, each of an
    // age and experience chosen by `random` (a number in [0, count)) within
    // the bounds, in `year`, with the start items (`startItems`; a bag
    // filled row by row, each item covering `shapeOf` its number); full HP
    // and SP.
    [[nodiscard]] std::array<Character, 4> make(int year, const Random& random, const ItemTables& tables,
                                                const std::function<ItemShape(std::int32_t)>& shapeOf) const;

    // Whether Quick Start made the party (`quickStartParty`).
    [[nodiscard]] bool quick() const noexcept { return m_quick; }

private:
    const CharacterRules* m_rules;
    PartyCreationRules m_creation;
    std::array<CreationCharacter, 4> m_characters{};
    int m_pool = 0;
    bool m_quick = false;

    friend PartyCreation quickStartParty(const CharacterRules& rules, const PartyCreationRules& creation,
                                         std::vector<std::string> names);
};

// The party Quick Start makes (read from the exe): the four the screen
// starts with, given the statistics and picks of `creation.quickStart`.
[[nodiscard]] PartyCreation quickStartParty(const CharacterRules& rules, const PartyCreationRules& creation,
                                            std::vector<std::string> names);

} // namespace mm6r::rules
