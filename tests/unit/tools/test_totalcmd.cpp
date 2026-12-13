// The plugin of Total Commander, loaded and called as it does.

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>
#include <windows.h>

#include "support/lod_builder.h"
#include "support/temp_dir.h"
#include "wcx.h"

namespace wcx = mm6r::wcx;
using mm6r::test::LodBuilder;
using mm6r::test::TempDir;

namespace {

class Plugin {
public:
    Plugin() : m_module(LoadLibraryW(std::filesystem::path(MM6R_WCX_FILE).c_str())) {}
    ~Plugin() {
        if (m_module != nullptr) {
            FreeLibrary(m_module);
        }
    }
    Plugin(const Plugin&) = delete;
    Plugin& operator=(const Plugin&) = delete;

    template <class Function>
    [[nodiscard]] Function function(const char* name) const {
        REQUIRE(m_module != nullptr);
        const auto address = GetProcAddress(m_module, name);
        REQUIRE_MESSAGE(address != nullptr, name);
        return reinterpret_cast<Function>(address);
    }

private:
    HMODULE m_module;
};

std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

int g_done = 0;

int __stdcall countDone(wchar_t* /*name*/, int size) {
    g_done += size;
    return 1;
}

int __stdcall stopAtOnce(wchar_t* /*name*/, int /*size*/) {
    return 0;
}

} // namespace

TEST_CASE("totalcmd: the plugin lists a save and extracts from it") {
    TempDir dir;
    // A directory not of ASCII letters: the wide functions are the ones called.
    const std::filesystem::path home = dir.path() / L"сейв";
    dir.write(home / "save.mm6", LodBuilder("MMVI", "")
                                     .directory("chapter")
                                     .entry("header.bin", "first")
                                     .entry("party.bin", "the party")
                                     .build());
    dir.write("note.txt", "text");

    const Plugin plugin;
    const auto open = plugin.function<HANDLE(__stdcall*)(wcx::OpenArchiveData<wchar_t>*)>("OpenArchiveW");
    const auto readHeader =
        plugin.function<int(__stdcall*)(HANDLE, wcx::HeaderEx<wchar_t>*)>("ReadHeaderExW");
    const auto process =
        plugin.function<int(__stdcall*)(HANDLE, int, const wchar_t*, const wchar_t*)>("ProcessFileW");
    const auto setProgress =
        plugin.function<void(__stdcall*)(HANDLE, wcx::ProgressCall<wchar_t>)>("SetProcessDataProcW");
    const auto close = plugin.function<int(__stdcall*)(HANDLE)>("CloseArchive");
    const auto canHandle = plugin.function<BOOL(__stdcall*)(const wchar_t*)>("CanYouHandleThisFileW");

    const std::wstring save = (home / "save.mm6").wstring();
    const std::wstring note = (dir.path() / "note.txt").wstring();
    CHECK(canHandle(save.c_str()) != 0);
    CHECK(canHandle(note.c_str()) == 0);

    wcx::OpenArchiveData<wchar_t> bad{.archiveName = note.c_str()};
    CHECK(open(&bad) == nullptr);
    CHECK(bad.openResult == wcx::kUnknownFormat);

    wcx::OpenArchiveData<wchar_t> data{.archiveName = save.c_str()};
    HANDLE archive = open(&data);
    REQUIRE(archive != nullptr);
    CHECK(data.openResult == wcx::kSuccess);
    setProgress(nullptr, countDone);
    setProgress(archive, countDone);
    const auto header = std::make_unique<wcx::HeaderEx<wchar_t>>();
    REQUIRE(readHeader(archive, header.get()) == wcx::kSuccess);
    CHECK(std::wstring(header->fileName) == L"header.bin");
    CHECK(header->unpackedSize == 5);
    CHECK(header->time != 0);
    CHECK(process(archive, wcx::kSkip, nullptr, nullptr) == wcx::kSuccess);
    REQUIRE(readHeader(archive, header.get()) == wcx::kSuccess);
    CHECK(std::wstring(header->fileName) == L"party.bin");
    const auto target = home / "out.bin";
    CHECK(process(archive, wcx::kExtract, nullptr, target.c_str()) == wcx::kSuccess);
    CHECK(readFile(target) == "the party");
    CHECK(g_done == 9);
    CHECK(readHeader(archive, header.get()) == wcx::kEndArchive);
    CHECK(close(archive) == wcx::kSuccess);

    // Stopped by the user; a place that cannot be written to.
    archive = open(&data);
    REQUIRE(archive != nullptr);
    setProgress(archive, stopAtOnce);
    CHECK(process(archive, wcx::kTest, nullptr, nullptr) == wcx::kAborted);
    CHECK(process(archive, wcx::kExtract, (dir.path() / "none").c_str(), L"party.bin") == wcx::kCannotCreate);
    CHECK(close(archive) == wcx::kSuccess);
}

TEST_CASE("totalcmd: the functions without wide characters do the same") {
    TempDir dir;
    dir.write("save.mm6", LodBuilder("MMVI", "").directory("chapter").entry("clock.bin", "time").build());
    const Plugin plugin;
    const auto open = plugin.function<HANDLE(__stdcall*)(wcx::OpenArchiveData<char>*)>("OpenArchive");
    const auto readHeader = plugin.function<int(__stdcall*)(HANDLE, wcx::Header*)>("ReadHeader");
    const auto readHeaderEx = plugin.function<int(__stdcall*)(HANDLE, wcx::HeaderEx<char>*)>("ReadHeaderEx");
    const auto process =
        plugin.function<int(__stdcall*)(HANDLE, int, const char*, const char*)>("ProcessFile");
    const auto close = plugin.function<int(__stdcall*)(HANDLE)>("CloseArchive");

    const std::string save = (dir.path() / "save.mm6").string();
    wcx::OpenArchiveData<char> data{.archiveName = save.c_str()};
    HANDLE archive = open(&data);
    REQUIRE(archive != nullptr);
    wcx::Header header{};
    REQUIRE(readHeader(archive, &header) == wcx::kSuccess);
    CHECK(std::string(header.fileName) == "clock.bin");
    CHECK(header.unpackedSize == 4);
    const auto wider = std::make_unique<wcx::HeaderEx<char>>();
    REQUIRE(readHeaderEx(archive, wider.get()) == wcx::kSuccess);
    CHECK(std::string(wider->fileName) == "clock.bin");
    CHECK(process(archive, wcx::kExtract, dir.path().string().c_str(), "out.bin") == wcx::kSuccess);
    CHECK(readFile(dir.path() / "out.bin") == "time");
    CHECK(close(archive) == wcx::kSuccess);
}
