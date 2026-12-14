# 04. Правила, навыки и классы

## Цель

Все правила навыков и классов — данные. Движок знает только **типы эффектов**; уровни, потолки, цены и числа приходят из `rules/*.json`.

- Профиль **`mm6`** — механика оригинала: мастерство Basic / Expert / Master; класс либо может изучить навык до Master, либо не может вовсе.
- **`enhanced`** — не один профиль, а любой набор возможностей из списка, хотя бы одна (ADR-0016); `enhanced.json` ниже означает слои выбранных возможностей. Возможности этого документа: Grandmaster и потолок мастерства для каждой пары «класс × навык» с учётом ступени продвижения, с учителями Грандмастера.
- Возможности выбираются в начале игры, хранятся в сохранении, менять их посреди игры нельзя; если не выбрано ничего, игра — `mm6`.

## Понятия

Навык = **уровень** (1…`maxSkillLevel`, покупается очками навыков) + **мастерство** (покупается у учителя).

| Мастерство | Код | mm6 | enhanced |
| --- | --- | --- | --- |
| Нет | `None` | да | да |
| Обычный | `Basic` | да | да |
| Эксперт | `Expert` | да | да |
| Мастер | `Master` | да | да |
| Грандмастер | `Grandmaster` | нет | да |

Навыки MM6 (31; сверить с `skilldes.txt`):

| Категория | Навыки |
| --- | --- |
| Оружие | Staff, Sword, Dagger, Axe, Spear, Bow, Mace, Blaster |
| Броня | Leather, Chain, Plate, Shield |
| Магия | Fire, Air, Water, Earth, Spirit, Mind, Body, Light, Dark |
| Прочие | Identify Item, Merchant, Repair Item, Body Building, Meditation, Perception, Diplomacy, Thievery, Disarm Trap, Learning |

Классы — линии из трёх ступеней (tier 0/1/2):

| Линия | Tier 0 | Tier 1 | Tier 2 |
| --- | --- | --- | --- |
| Knight | Knight | Cavalier | Champion |
| Paladin | Paladin | Crusader | Hero |
| Archer | Archer | Battle Mage | Warrior Mage |
| Cleric | Cleric | Priest | High Priest |
| Sorcerer | Sorcerer | Wizard | Arch Mage |
| Druid | Druid | Great Druid | Arch Druid |

## C++ модель (`src/rules`)

```cpp
enum class Mastery : uint8_t { None, Basic, Expert, Master, Grandmaster };
enum class SkillCategory : uint8_t { Weapon, Armor, Magic, Misc };
using SkillId = uint16_t; using ClassLineId = uint8_t;

struct PerLevelBonus {            // бонус = k * skillLevel
    enum class Stat : uint8_t { Attack, Damage, ArmorClass, Recovery,
                                ResistAll, SpellPoints, HitPoints } stat;
    float k;
};
struct Flag {
    enum class Kind : uint8_t { OffHandAllowed, NoArmorRecoveryPenalty,
                                DoubleShot, IgnoreArmor, HalfPhysDamage } kind;
};
struct SpellAccess { Mastery maxSpellMastery; };
using Effect = std::variant<PerLevelBonus, Flag, SpellAccess>;

struct MasteryDef {
    uint8_t  minSkillLevel = 0;
    uint32_t trainCost = 0;
    std::vector<Effect> effects;   // накопительно с нижними ступенями
};
struct SkillDef {
    SkillId id; std::string key; SkillCategory category;
    uint16_t originalIndex;        // строка skilldes.txt -> имя/описание
    std::array<std::optional<MasteryDef>, 5> mastery;
};
struct ClassTier { std::string key; uint16_t originalIndex; };
struct ClassLineDef {
    ClassLineId id; std::string key;
    std::array<ClassTier, 3> tiers;
    std::unordered_map<SkillId, std::array<Mastery, 3>> caps; // нет записи = недоступен
};
struct TrainerDef {
    std::string key, mapKey;
    std::optional<uint16_t> originalNpc;
    std::optional<glm::ivec3> position;
    SkillId skill; Mastery teaches;
    uint8_t minCharLevel = 0, minTier = 0;
};
struct Ruleset {
    std::string profile; uint32_t hash; uint8_t maxSkillLevel = 60;
    std::vector<SkillDef> skills;
    std::vector<ClassLineDef> classes;
    std::vector<TrainerDef> trainers;
    Mastery cap(ClassLineId, uint8_t tier, SkillId) const;
    bool canTrain(const game::Character&, SkillId, Mastery target) const;
};
```

Бонусы считает одна функция `rules::collectEffects(const Character&) -> EffectSummary`; бой, UI и магия читают только её результат.

## Формат файлов

JSON, который проверяют читатели его частей (M7): каждый читает свою часть в структуры C++ и называет путь первого неверного поля (`rules.json: classes[2].hitPoints.perLevel`); отдельная JSON Schema не ведётся, так как повторяла бы читателей и могла бы с ними разойтись. Объекты адресуются текстовыми ключами; числовые id назначает загрузчик.

`rules/mm6.json` (фрагмент; **числа — заглушки**, настоящие значения снимаются с оригинала в M7):

```json
{
  "profile": "mm6",
  "maxSkillLevel": 60,
  "skills": {
    "sword": {
      "category": "weapon", "originalIndex": 1,
      "mastery": {
        "basic":  { "effects": [ { "bonus": "attack", "k": 1 } ] },
        "expert": { "minSkillLevel": 4,  "trainCost": 2000, "effects": [ { "flag": "offHandAllowed" } ] },
        "master": { "minSkillLevel": 12, "trainCost": 5000, "effects": [ { "bonus": "recovery", "k": 1 } ] }
      }
    }
  },
  "classes": {
    "knight": {
      "tiers": ["knight", "cavalier", "champion"],
      "caps": { "sword": ["master", "master", "master"] }
    }
  }
}
```

`rules/enhanced.json` — только отличия:

```json
{
  "profile": "enhanced",
  "extends": "mm6",
  "skills": {
    "sword": { "mastery": { "grandmaster": { "minSkillLevel": 20, "trainCost": 10000,
                                             "effects": [ { "bonus": "damage", "k": 1 } ] } } }
  },
  "classes": {
    "knight":   { "caps": { "sword": ["expert", "master", "grandmaster"] } },
    "sorcerer": { "caps": { "fire": ["expert", "master", "grandmaster"], "sword": null } }
  },
  "trainers": {
    "gm_sword": { "map": "oute3", "position": [1200, -3400, 0], "skill": "sword",
                  "teaches": "grandmaster", "minCharLevel": 30, "minTier": 2 }
  }
}
```

Семантика слияния — JSON Merge Patch (RFC 7396, `nlohmann::json::merge_patch`): объекты сливаются, массивы заменяются целиком, `null` удаляет запись.

## Классы в `rules/mm6.json` (M7)

Первая часть модели с настоящими значениями: навыки, классы и ступени характеристик из exe (03), их читает `rules::loadCharacterRules` (`src/rules/classes.h`).

- `skills`: массив `{key, originalIndex, category, nameText}`: строка SKILLDES.TXT с названием и описанием, категория (weapon, armor, magic, misc) и название навыка в окне персонажа (GLOBAL.TXT); 31 навык в порядке SKILLDES.TXT. Навык может иметь `classPoints`: `{to: hitPoints | spellPoints, byMastery: [Basic, Expert, Master]}` — его уровень × очки класса за уровень на его ранге × множитель мастерства (Bodybuilding и Meditation, 08).
- `classes`: массив в порядке exe и Class.txt (строка ранга t класса i — 1 + 3i + t) из `{key, tiers, hitPoints, spellPoints, startStatistics, skills}`; `hitPoints` и `spellPoints` — `{base, perLevel: [ранг 0, 1, 2]}`, `spellPoints.statistics` — характеристики, чьи эффекты дают SP (у рыцаря никаких, у друида интеллект и личность, измерено в оригинале, 08); `skills` сопоставляет навыку `start`, `offered` (можно выбрать при создании партии) или `learned` (только в игре), а навыка, которого нет в списке, у класса не бывает.
- `statisticEffects`: ступени `[from, effect]`, от высшей, последняя — от 0.
- У навыка могут быть и `attack`, `damage` и `armorClass`, каждое `[Basic, Expert, Master]`: за уровень — что его оружие в руке прибавляет к атаке и урону и что надетый предмет или оружие в руке этого навыка прибавляет к классу брони; `ignoresMight` (сила ничего не прибавляет к его урону: лук, бластер) и `shoots` (его оружие в руке стреляет вместо лука: бластер). Тип и навык предмета берутся из ITEMS.TXT.
- `conditions`: в порядке сохранений, `{key, statisticPercents}`; `conditionPriority`: их ключи, главное первым; `conditionsUnable`: ключи тех, при которых персонаж не может действовать (их пропускает Tab, 08). `characterLimits`: `minimumDamage`, `minimumArmorClass`, `minimumSpellPoints`, `twoHandedExtraDice` (08); граница, которой нет, ничего не ограничивает. `itemBonuses`: `standard` — цель каждой строки `STDITEMS.TXT` по порядку (характеристика, `hitPoints`, `spellPoints`, `armorClass`, `fire`, `electricity`, `cold`, `poison`; величину даёт предмет), и `special` — по номеру строки `SPCITEMS.TXT` с 1, что она прибавляет (`{"level": 5}`; также `level` и `magic`); строки, которых нет, ничего не прибавляют в окне (08). `trade`: `merchant` (`base`, `perLevel` по мастерству, в процентах), `bonusValuePerStrength`, `sale` (`multiplierAdd`, `generalStoreDivisor`, `minimum`); `training`: `experience`, `skillPoints` (`base`, `perLevels`); `teachers`: `expertLevel`, `expertCost` по ключу навыка, `firstTopic` и `skills` (навыки тем учителей по порядку) (`rules::TradeRules`, 08). `shops`: `kinds` (по типу дома: `shelf`, `goods`, `buys` по назначению, `general`) и `words` (слово заметок дизайнеров о товаре: назначения `equip` и группы навыков `skills` ITEMS.TXT, которые оно обозначает) (`rules::ShopRules`, 08).
- `rules::Character` (`src/rules/character.h`) хранит персонажа так, как сохранение (`importCharacter`); `rules::collectEffects` даёт то, что показывает окно персонажа (08).

HP = `hitPoints.base` + `hitPoints.perLevel[ранг]` × (уровень + эффект выносливости); SP — так же, с суммой эффектов `spellPoints.statistics` (08). Предметы, заклинания и состояния пока не учитываются. В профиле `mm6` класс, у которого навык есть, может довести его до Master (caps выше); это и учителя — следующая часть.

## Слои

1. Оригинальные данные игрока — имена и описания навыков и классов.
2. `mm6.json` — механика оригинала (в т.ч. доступность навыков по классам, зашитая в exe — **проверить**).
3. Слои выбранных возможностей enhanced — поверх `mm6` (ADR-0016).
4. `rules/user/*.json` — локальные правки и моды, по алфавиту.

Загрузчик (`rules::loadRuleset`, `src/rules/ruleset.h`, M7): цепочка `extends` → merge patch → `rules/user/*.json` в порядке имён → хэш (FNV-1a, 64 бита) канонического JSON (ключи отсортированы, без пробелов) → чтение и проверка каждой части; `profile` итога должен быть тем, что просили.

## Валидация (ошибка = отказ загрузки с путём до поля)

- все ключи в `caps` и `trainers` существуют (навык, класс, карта);
- потолок не убывает по ступеням;
- для каждого достижимого мастерства есть `MasteryDef`;
- для каждого достижимого мастерства выше Basic есть учитель;
- `minSkillLevel` растёт по ступеням и ≤ `maxSkillLevel`.

## Сохранения

Хранят выбранные возможности и `hash`; навыки персонажей — по текстовым ключам. Другой хэш → предупреждение, мастерство урезается до текущего потолка с возвратом золота; смена набора возможностей запрещена.

## Открытые вопросы

- Эффекты Грандмастера: брать из MM7 или калибровать под MM6 (Blaster, часть заклинаний без аналогов).
- Нужны ли GM-параметры для каждого заклинания (`SpellDef` с параметрами по мастерству).
- Учителя GM: новые NPC или существующие мастера с условием.
- Подтягивать ли монстров поздней игры в enhanced.
