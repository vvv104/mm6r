#include "mm6r/rules/sounds.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <string>
#include <utility>

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

std::string lower(std::string_view text) {
    std::string out(text);
    for (auto& c : out) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return out;
}

} // namespace

Result<SoundRules> parseSoundRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto where = std::format("{}: sounds", source);
    const auto entry = root.find("sounds");
    if (entry == root.end() || !entry->is_object()) {
        return makeError("an object is required", where);
    }
    SoundRules out;
    const auto hearing = entry->find("hearing");
    if (hearing == entry->end() || !hearing->is_number() || hearing->get<float>() <= 0.0f) {
        return makeError("a number above 0 is required", where + ".hearing");
    }
    out.hearing = hearing->get<float>();
    if (const auto shrunk = entry->find("shrunk"); shrunk != entry->end()) {
        if (!shrunk->is_array() || !std::ranges::all_of(*shrunk, [](const nlohmann::json& pitch) {
                return pitch.is_number() && pitch.get<float>() > 0.0f;
            })) {
            return makeError("an array of numbers above 0 is required", where + ".shrunk");
        }
        out.shrunk = shrunk->get<std::vector<float>>();
    }
    const auto monsters = entry->find("monsters");
    if (monsters == entry->end() || !monsters->is_object()) {
        return makeError("an object is required", where + ".monsters");
    }
    for (const auto& [name, field] :
         {std::pair{"pursuing", &out.pursuing}, std::pair{"fidgeting", &out.fidgeting},
          std::pair{"standing", &out.standing}}) {
        const auto value = monsters->find(name);
        if (value == monsters->end() || !value->is_number_integer() || value->get<int>() < 0 ||
            value->get<int>() > 100) {
            return makeError("a whole number from 0 to 100 is required",
                             std::format("{}.monsters.{}", where, name));
        }
        *field = value->get<int>();
    }
    const auto swings = entry->find("swings");
    if (swings == entry->end() || !swings->is_object()) {
        return makeError("an object is required", where + ".swings");
    }
    for (const auto& [skill, id] : swings->items()) {
        if (!id.is_number_unsigned()) {
            return makeError("a sound number is required", std::format("{}.swings.{}", where, skill));
        }
        out.swings[lower(skill)] = id.get<std::uint32_t>();
    }
    const auto unarmed = entry->find("unarmed");
    if (unarmed == entry->end() || !unarmed->is_number_unsigned()) {
        return makeError("a sound number is required", where + ".unarmed");
    }
    out.unarmed = unarmed->get<std::uint32_t>();
    const auto steps = entry->find("steps");
    if (steps == entry->end() || !steps->is_object()) {
        return makeError("an object is required", where + ".steps");
    }
    const auto number = [&](const char* name) -> const nlohmann::json* {
        const auto value = steps->find(name);
        return value != steps->end() && value->is_number_integer() ? &*value : nullptr;
    };
    for (const auto& [name, field] :
         {std::pair{"wood", &out.steps.wood}, std::pair{"water", &out.steps.water},
          std::pair{"dirt", &out.steps.dirt}, std::pair{"tiles", &out.steps.tiles}}) {
        const auto* value = number(name);
        if (value == nullptr || value->get<std::int64_t>() <= 0) {
            return makeError("a sound number is required", std::format("{}.steps.{}", where, name));
        }
        *field = value->get<std::uint32_t>();
    }
    const auto* run = number("run");
    const auto* restart = number("restart");
    const auto least = steps->find("least");
    if (run == nullptr || restart == nullptr || restart->get<int>() < 0 || least == steps->end() ||
        !least->is_number() || least->get<float>() < 0.0f) {
        return makeError("run, restart and least are required", where + ".steps");
    }
    out.steps.run = run->get<std::int32_t>();
    out.steps.restart = restart->get<std::int32_t>();
    out.steps.least = least->get<float>();
    if (const auto near = steps->find("nearGround"); near != steps->end()) {
        if (!near->is_number() || near->get<float>() < 0.0f) {
            return makeError("a height is required", where + ".steps.nearGround");
        }
        out.steps.nearGround = near->get<float>();
    }
    const auto doors = entry->find("doors");
    if (doors == entry->end() || !doors->is_array()) {
        return makeError("a list of sound numbers is required", where + ".doors");
    }
    for (const auto& id : *doors) {
        if (!id.is_number_unsigned()) {
            return makeError("a list of sound numbers is required", where + ".doors");
        }
        out.doors.push_back(id.get<std::uint32_t>());
    }
    const auto named = entry->find("named");
    if (named == entry->end() || !named->is_object()) {
        return makeError("an object is required", where + ".named");
    }
    for (const auto& [name, id] : named->items()) {
        if (!id.is_number_unsigned()) {
            return makeError("a sound number is required", std::format("{}.named.{}", where, name));
        }
        out.named[name] = id.get<std::uint32_t>();
    }
    const auto behind = entry->find("behind");
    if (behind == entry->end() || !behind->is_object()) {
        return makeError("an object is required", where + ".behind");
    }
    const auto gain = behind->find("gain");
    const auto cutoff = behind->find("cutoff");
    if (gain == behind->end() || !gain->is_number() || gain->get<float>() < 0.0f ||
        gain->get<float>() > 1.0f || cutoff == behind->end() || !cutoff->is_number() ||
        cutoff->get<float>() < 0.0f) {
        return makeError("gain from 0 to 1 and cutoff from 0 are required", where + ".behind");
    }
    out.behindGain = gain->get<float>();
    out.behindCutoff = cutoff->get<float>();
    const auto missiles = entry->find("missiles");
    if (missiles == entry->end() || !missiles->is_object()) {
        return makeError("an object is required", where + ".missiles");
    }
    for (const auto& [name, field] :
         {std::pair{"explodes", &out.explodes}, std::pair{"arrows", &out.arrows}}) {
        const auto list = missiles->find(name);
        if (list == missiles->end() || !list->is_array()) {
            return makeError("a list of objects is required", std::format("{}.missiles.{}", where, name));
        }
        for (const auto& kind : *list) {
            if (!kind.is_number_unsigned()) {
                return makeError("a list of objects is required", std::format("{}.missiles.{}", where, name));
            }
            field->push_back(kind.get<std::uint16_t>());
        }
    }
    const auto quiet = missiles->find("quietBurst");
    if (quiet == missiles->end() || !quiet->is_number_unsigned()) {
        return makeError("an object is required", where + ".missiles.quietBurst");
    }
    out.quietBurst = quiet->get<std::uint16_t>();
    const auto speech = entry->find("speech");
    if (speech == entry->end() || !speech->is_object()) {
        return makeError("an object is required", where + ".speech");
    }
    const auto first = speech->find("first");
    const auto perVoice = speech->find("perVoice");
    const auto takes = speech->find("takes");
    if (first == speech->end() || !first->is_number_unsigned() || perVoice == speech->end() ||
        !perVoice->is_number_unsigned() || takes == speech->end() || !takes->is_array()) {
        return makeError("first, perVoice and takes are required", where + ".speech");
    }
    out.speechFirst = first->get<std::uint32_t>();
    out.speechPerVoice = perVoice->get<std::uint32_t>();
    for (const auto& row : *takes) {
        if (!row.is_array()) {
            return makeError("a list of lists of takes is required", where + ".speech.takes");
        }
        auto& counts = out.speechTakes.emplace_back();
        for (const auto& count : row) {
            if (!count.is_number_unsigned()) {
                return makeError("a list of lists of takes is required", where + ".speech.takes");
            }
            counts.push_back(count.get<int>());
        }
    }
    const auto keepers = entry->find("keepers");
    if (keepers == entry->end() || !keepers->is_object()) {
        return makeError("an object is required", where + ".keepers");
    }
    const auto voices = keepers->find("voices");
    const auto lines = keepers->find("lines");
    const auto greeting = keepers->find("greeting");
    if (voices == keepers->end() || !voices->is_array() || lines == keepers->end() ||
        !lines->is_number_unsigned() || greeting == keepers->end() || !greeting->is_number_unsigned()) {
        return makeError("voices, lines and greeting are required", where + ".keepers");
    }
    for (const auto& voice : *voices) {
        if (!voice.is_number_unsigned()) {
            return makeError("a list of voices is required", where + ".keepers.voices");
        }
        out.keeperVoices.push_back(voice.get<int>());
    }
    out.voiceLines = lines->get<std::uint32_t>();
    out.greeting = greeting->get<int>();
    try {
        out.goingIn = keepers->at("goingIn").get<int>();
        for (const auto& [house, door] : keepers->at("doors").items()) {
            out.entranceLines[static_cast<std::uint32_t>(std::stoul(house))] = {
                .turnedBack = door.value("turnedBack", 0),
                .quest = door.value("quest", 0),
                .goingIn = door.value("goingIn", out.goingIn)};
        }
        out.rich = keepers->at("rich").get<std::int64_t>();
        out.answer = keepers->at("answer").at("reaction").get<std::string>();
        out.answerTicks = keepers->at("answer").at("ticks").get<int>();
        for (const auto& group : keepers->at("says")) {
            for (const auto& picture : group.at("pictures")) {
                for (const auto& [said, line] : group.at("lines").items()) {
                    out.keeperSays[picture.get<int>()][said] = line.get<int>();
                }
            }
        }
    } catch (const std::exception&) {
        return makeError("goingIn, doors by house, rich, answer and says are required", where + ".keepers");
    }
    const auto sets = steps->find("tileSets");
    if (sets == steps->end() || !sets->is_array()) {
        return makeError("a list of [tile set, sound] is required", where + ".steps.tileSets");
    }
    for (const auto& pair : *sets) {
        if (!pair.is_array() || pair.size() != 2 || !pair[0].is_number_unsigned() ||
            !pair[1].is_number_unsigned()) {
            return makeError("a list of [tile set, sound] is required", where + ".steps.tileSets");
        }
        out.steps.tileSets[pair[0].get<std::uint16_t>()] = pair[1].get<std::uint32_t>();
    }
    return out;
}

int speechTakeCount(const SoundRules& rules, int kind, int voice) {
    if (kind < 0 || voice < 0 || static_cast<std::size_t>(kind) >= rules.speechTakes.size()) {
        return 0;
    }
    const auto& counts = rules.speechTakes[static_cast<std::size_t>(kind)];
    return static_cast<std::size_t>(voice) < counts.size() ? counts[static_cast<std::size_t>(voice)] : 0;
}

std::uint32_t speechSound(const SoundRules& rules, int kind, int voice, int take) {
    if (take < 0 || take >= speechTakeCount(rules, kind, voice)) {
        return 0;
    }
    return rules.speechFirst + (rules.speechPerVoice * static_cast<std::uint32_t>(voice)) +
           (2U * static_cast<std::uint32_t>(kind)) + static_cast<std::uint32_t>(take);
}

std::uint32_t keeperLine(const SoundRules& rules, int picture, int line) {
    if (picture < 0 || static_cast<std::size_t>(picture) >= rules.keeperVoices.size()) {
        return 0;
    }
    const int voice = rules.keeperVoices[static_cast<std::size_t>(picture)];
    return voice == 0 ? 0
                      : rules.voiceLines + (100U * static_cast<std::uint32_t>(voice)) +
                            static_cast<std::uint32_t>(line);
}

std::uint32_t keeperSays(const SoundRules& rules, int picture, std::string_view said) {
    const auto lines = rules.keeperSays.find(picture);
    if (lines == rules.keeperSays.end()) {
        return 0;
    }
    const auto line = lines->second.find(said);
    return line != lines->second.end() ? keeperLine(rules, picture, line->second) : 0;
}

std::uint32_t namedSound(const SoundRules& rules, std::string_view name) {
    const auto found = rules.named.find(name);
    return found != rules.named.end() ? found->second : 0;
}

std::uint32_t swingSound(const SoundRules& rules, std::string_view skill) {
    const auto found = rules.swings.find(lower(skill));
    return found != rules.swings.end() ? found->second : rules.unarmed;
}

} // namespace mm6r::rules
