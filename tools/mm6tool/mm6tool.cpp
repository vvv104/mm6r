#include "mm6r/tools/mm6tool.h"

#include "mm6r/data/lod_archive.h"

#include <filesystem>
#include <format>
#include <fstream>
#include <ostream>
#include <string>

namespace mm6r::tools {

namespace {

constexpr std::string_view kUsage =
    "usage: mm6tool <command> [arguments]\n"
    "\n"
    "commands:\n"
    "  list <archive.lod>                list entries: name, size, directory\n"
    "  extract <archive.lod> <directory> write every entry as stored\n";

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

int extract(const std::filesystem::path& path, const std::filesystem::path& directory, std::ostream& out,
            std::ostream& err) {
    const auto archive = data::LodArchive::open(path);
    if (!archive) {
        return fail(err, archive.error());
    }
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
        return fail(err, core::makeError("cannot create directory: " + error.message(), directory.string()));
    }
    for (const auto& entry : archive.value().entries()) {
        if (!isSafeFileName(entry.name)) {
            return fail(err, core::makeError("unsafe entry name", entry.name));
        }
        const auto bytes = archive.value().data(entry);
        std::ofstream file(directory / entry.name, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!file) {
            return fail(err, core::makeError("cannot write file", (directory / entry.name).string()));
        }
    }
    out << std::format("{} entries extracted to {}\n", archive.value().entries().size(), directory.string());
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
        return extract(std::filesystem::path(args[1]), std::filesystem::path(args[2]), out, err);
    }
    return usage(err);
}

} // namespace mm6r::tools
