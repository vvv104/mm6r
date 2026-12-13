#include "mm6r/tools/mm6tool.h"

#include "mm6r/core/png.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_image.h"
#include "mm6r/data/lod_inventory.h"
#include "mm6r/data/lod_sprite.h"
#include "mm6r/tools/game_container.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

namespace mm6r::tools {

namespace {

constexpr std::string_view kUsage =
    "usage: mm6tool <command> [arguments]\n"
    "\n"
    "commands:\n"
    "  list <archive.lod>                list entries: name, size, directory\n"
    "  extract [--png] <archive.lod> <directory>\n"
    "                                    write every entry as stored; with --png,\n"
    "                                    images and sprites as <name>.png (sprite\n"
    "                                    palettes come from bitmaps.lod next to it)\n"
    "  unpack <archive> <directory>      write the files of a *.lod, a save (*.mm6), a *.snd\n"
    "                                    or a *.vid ready to open: decompressed, pictures as\n"
    "                                    PNG, palettes as ACT, sounds as WAV, videos as SMK\n"
    "  inventory <game dir> [<out dir>]  describe every entry of <game dir>/data/*.lod\n"
    "                                    into inventory.json and inventory.csv\n";

int usage(std::ostream& err) {
    err << kUsage;
    return kExitUsage;
}

int fail(std::ostream& err, const core::Error& error) {
    err << "error: " << error.message;
    if (!error.context.empty()) {
        err << " (" << error.context << ")";
    }
    err << '\n';
    return kExitFailure;
}

// An entry name becomes a file name; it must not point anywhere else.
bool isSafeFileName(std::string_view name) {
    return !name.empty() && name != "." && name != ".." &&
           name.find_first_of("/\\:") == std::string_view::npos;
}

int list(const std::filesystem::path& path, std::ostream& out, std::ostream& err) {
    const auto archive = data::LodArchive::open(path);
    if (!archive) {
        return fail(err, archive.error());
    }
    for (const auto& entry : archive.value().entries()) {
        out << std::format("{:<16} {:>10}  {}\n", entry.name, entry.size, entry.directory);
    }
    out << std::format("{} entries\n", archive.value().entries().size());
    return kExitOk;
}

core::Result<void> writeFile(const std::filesystem::path& path, std::span<const std::byte> bytes) {
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) {
        return core::makeError("cannot write file", path.string());
    }
    return {};
}

core::Result<std::vector<std::byte>> spriteToPng(std::span<const std::byte> bytes, const std::string& name,
                                                 const data::LodArchive& bitmaps) {
    const auto sprite = data::decodeLodSprite(bytes, name);
    if (!sprite) {
        return sprite.error();
    }
    const auto palette = spritePalette(bitmaps, sprite.value().paletteId);
    if (!palette) {
        return palette.error();
    }
    return core::encodePng(data::toImage(sprite.value(), palette.value()));
}

int extract(const std::filesystem::path& path, const std::filesystem::path& directory, bool png,
            std::ostream& out, std::ostream& err) {
    const auto archive = data::LodArchive::open(path);
    if (!archive) {
        return fail(err, archive.error());
    }
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
        return fail(err, core::makeError("cannot create directory: " + error.message(), directory.string()));
    }
    const auto infos = data::describeEntries(archive.value(), path.filename().string());
    const auto entries = archive.value().entries();
    std::optional<data::LodArchive> bitmaps;
    if (png &&
        std::ranges::any_of(infos, [](const auto& i) { return i.kind == data::LodEntryKind::Sprite; })) {
        auto opened = openSiblingBitmaps(path);
        if (!opened) {
            return fail(err, opened.error());
        }
        bitmaps = std::move(opened).value();
    }
    int images = 0;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& entry = entries[i];
        if (!isSafeFileName(entry.name)) {
            return fail(err, core::makeError("unsafe entry name", entry.name));
        }
        const auto bytes = archive.value().data(entry);
        if (png && infos[i].kind == data::LodEntryKind::Image) {
            const auto image = data::decodeLodImage(bytes, entry.name);
            if (!image) {
                return fail(err, image.error());
            }
            const auto encoded = core::encodePng(data::toImage(image.value()));
            if (auto written = writeFile(directory / (entry.name + ".png"), encoded); !written) {
                return fail(err, written.error());
            }
            ++images;
            continue;
        }
        if (png && infos[i].kind == data::LodEntryKind::Sprite) {
            const auto encoded = spriteToPng(bytes, entry.name, *bitmaps);
            if (!encoded) {
                return fail(err, encoded.error());
            }
            if (auto written = writeFile(directory / (entry.name + ".png"), encoded.value()); !written) {
                return fail(err, written.error());
            }
            ++images;
            continue;
        }
        if (auto written = writeFile(directory / entry.name, bytes); !written) {
            return fail(err, written.error());
        }
    }
    out << std::format("{} entries extracted to {}", entries.size(), directory.string());
    if (png) {
        out << std::format(" ({} as PNG)", images);
    }
    out << '\n';
    return kExitOk;
}

int unpack(const std::filesystem::path& path, const std::filesystem::path& directory, std::ostream& out,
           std::ostream& err) {
    const auto container = GameContainer::open(path, PictureForm::Png);
    if (!container) {
        return fail(err, container.error());
    }
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
        return fail(err, core::makeError("cannot create directory: " + error.message(), directory.string()));
    }
    const auto files = container.value().files();
    std::size_t failed = 0;
    for (std::size_t i = 0; i < files.size(); ++i) {
        const auto bytes = container.value().read(i);
        const auto written = bytes ? writeFile(directory / files[i].name, bytes.value()) : bytes.error();
        // One bad file does not keep the rest from coming out.
        if (!written) {
            (void)fail(err, written.error());
            ++failed;
        }
    }
    out << std::format("{} of {} files unpacked to {}\n", files.size() - failed, files.size(),
                       directory.string());
    return failed == 0 ? kExitOk : kExitFailure;
}

// CSV field: quoted when it contains a separator, a quote or a line break.
std::string csvField(std::string_view text) {
    if (text.find_first_of(",\"\r\n") == std::string_view::npos) {
        return std::string(text);
    }
    std::string quoted = "\"";
    for (const char c : text) {
        quoted += c;
        if (c == '"') {
            quoted += '"';
        }
    }
    quoted += '"';
    return quoted;
}

bool hasLodExtension(const std::filesystem::path& path) {
    std::string extension = path.extension().string();
    for (char& c : extension) {
        c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }
    return extension == ".lod";
}

int inventory(const std::filesystem::path& gameDir, const std::filesystem::path& outDir, std::ostream& out,
              std::ostream& err) {
    const std::filesystem::path dataDir = gameDir / "data";
    std::error_code error;
    if (!std::filesystem::is_directory(dataDir, error)) {
        return fail(err, core::makeError("no data directory", dataDir.string()));
    }
    std::vector<std::filesystem::path> archives;
    for (const auto& file : std::filesystem::directory_iterator(dataDir, error)) {
        if (file.is_regular_file() && hasLodExtension(file.path())) {
            archives.push_back(file.path());
        }
    }
    std::ranges::sort(archives);

    nlohmann::json json;
    json["archives"] = nlohmann::json::array();
    json["entries"] = nlohmann::json::array();
    std::map<std::string, int> summary;
    std::string csv = "archive,name,kind,stored_size,unpacked_size,width,height,key\n";

    for (const auto& path : archives) {
        const auto archive = data::LodArchive::open(path);
        if (!archive) {
            return fail(err, archive.error());
        }
        const std::string fileName = path.filename().string();
        json["archives"].push_back({{"file", fileName},
                                    {"version", archive.value().version()},
                                    {"description", archive.value().description()},
                                    {"entries", archive.value().entries().size()}});
        for (const auto& info : data::describeEntries(archive.value(), fileName)) {
            const std::string kind(data::kindName(info.kind));
            ++summary[kind];
            json["entries"].push_back({{"archive", info.archive},
                                       {"name", info.name},
                                       {"kind", kind},
                                       {"storedSize", info.storedSize},
                                       {"unpackedSize", info.unpackedSize},
                                       {"width", info.width},
                                       {"height", info.height},
                                       {"key", info.key}});
            csv +=
                std::format("{},{},{},{},{},{},{},{}\n", csvField(info.archive), csvField(info.name), kind,
                            info.storedSize, info.unpackedSize, info.width, info.height, csvField(info.key));
        }
    }
    json["summary"] = summary;

    std::filesystem::create_directories(outDir, error);
    if (error) {
        return fail(err, core::makeError("cannot create directory: " + error.message(), outDir.string()));
    }
    std::ofstream jsonFile(outDir / "inventory.json", std::ios::binary);
    jsonFile << json.dump(1) << '\n';
    std::ofstream csvFile(outDir / "inventory.csv", std::ios::binary);
    csvFile << csv;
    if (!jsonFile || !csvFile) {
        return fail(err, core::makeError("cannot write inventory", outDir.string()));
    }

    out << std::format("{} archives, {} entries\n", archives.size(), json["entries"].size());
    for (const auto& [kind, count] : summary) {
        out << std::format("  {:<13} {}\n", kind, count);
    }
    out << std::format("written to {}\n", outDir.string());
    return kExitOk;
}

} // namespace

int run(std::span<const std::string_view> args, std::ostream& out, std::ostream& err) {
    if (args.empty()) {
        return usage(err);
    }
    const std::string_view command = args[0];
    if (command == "list" && args.size() == 2) {
        return list(std::filesystem::path(args[1]), out, err);
    }
    if (command == "extract" && args.size() == 3) {
        return extract(std::filesystem::path(args[1]), std::filesystem::path(args[2]), false, out, err);
    }
    if (command == "extract" && args.size() == 4 && args[1] == "--png") {
        return extract(std::filesystem::path(args[2]), std::filesystem::path(args[3]), true, out, err);
    }
    if (command == "unpack" && args.size() == 3) {
        return unpack(std::filesystem::path(args[1]), std::filesystem::path(args[2]), out, err);
    }
    if (command == "inventory" && (args.size() == 2 || args.size() == 3)) {
        const std::filesystem::path outDir = args.size() == 3 ? std::filesystem::path(args[2]) : ".";
        return inventory(std::filesystem::path(args[1]), outDir, out, err);
    }
    return usage(err);
}

} // namespace mm6r::tools
