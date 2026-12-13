#pragma once

// The interface Total Commander calls a packer plugin (WCX) by: what of it
// this plugin and its test use, written down from its description.

#include <cstdint>

namespace mm6r::wcx {

inline constexpr int kSuccess = 0;
inline constexpr int kEndArchive = 10;
inline constexpr int kNoMemory = 11;
inline constexpr int kBadData = 12;
inline constexpr int kUnknownFormat = 14;
inline constexpr int kCannotCreate = 16;
inline constexpr int kCannotWrite = 19;
inline constexpr int kAborted = 21;

// What to do with the file whose header was read last.
inline constexpr int kSkip = 0;
inline constexpr int kTest = 1;
inline constexpr int kExtract = 2;

// GetPackerCaps.
inline constexpr int kCapMultiple = 4;     // several files in an archive
inline constexpr int kCapByContent = 64;   // knows its archives by what is in them
inline constexpr int kCapSearchText = 128; // text may be searched for in them

inline constexpr int kAttributeArchive = 0x20;

template <class Char>
struct OpenArchiveData {
    const Char* archiveName;
    int openMode;
    int openResult;
    Char* comment;
    int commentCapacity;
    int commentSize;
    int commentState;
};

// The header of a file, as ReadHeader takes it. What follows `attributes` in
// each (a comment never filled in) is Total Commander's and is not touched.
struct Header {
    char archiveName[260];
    char fileName[260];
    int flags;
    int packedSize;
    int unpackedSize;
    int hostSystem;
    int crc;
    int time; // as MS-DOS has it: date and time of 16 bits each
    int unpackVersion;
    int method;
    int attributes;
};

// As ReadHeaderEx and ReadHeaderExW take it.
template <class Char>
struct HeaderEx {
    Char archiveName[1024];
    Char fileName[1024];
    int flags;
    std::uint32_t packedSize;
    std::uint32_t packedSizeHigh;
    std::uint32_t unpackedSize;
    std::uint32_t unpackedSizeHigh;
    int hostSystem;
    int crc;
    int time;
    int unpackVersion;
    int method;
    int attributes;
};

// Told how many bytes were done; 0 back: the user stops it.
template <class Char>
using ProgressCall = int(__stdcall*)(Char* fileName, int size);

} // namespace mm6r::wcx
