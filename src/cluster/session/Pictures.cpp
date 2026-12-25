/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Pictures.cpp

File Description:
##  Pictures read by their bytes: pieces of a png / webp, segments
##  of a jpeg, the orientation of their EXIF
\**************************************************************/

#include "cluster/session/Pictures.hpp"
#include <functional>
#include <cstdint>
#include <vector>

#define PNG_HEAD 8          // the signature of a png
#define RIFF_HEAD 12        // "RIFF", its size, "WEBP"

/* tools */
struct Piece {              // a segment of a jpeg, a chunk of a png / webp
    std::string name;       // jpeg: its marker alone
    std::size_t at = 0;     // where it starts, its header included
    std::size_t size = 0;   // whole
    std::size_t data = 0;   // where its content starts
    std::size_t length = 0; // of its content
};

_cold static std::uint32_t number_(const std::string& bytes, const std::size_t at, const int count, const bool big)
{
    std::uint32_t value = 0;
    if (at + static_cast<std::size_t>(count) > bytes.size()) return 0;
    for (int i = 0; i < count; ++i) value = (value << 8U) | static_cast<unsigned char>(bytes[at + static_cast<std::size_t>(big ? i : count - 1 - i)]);
    return value;
}

_cold static std::string kind_(const std::string& bytes)
{
    if (bytes.starts_with("\x89PNG\r\n\x1a\n")) return "png";
    if (bytes.starts_with("\xff\xd8\xff")) return "jpeg";
    if (bytes.starts_with("GIF8")) return "gif";
    if (bytes.size() > RIFF_HEAD && bytes.starts_with("RIFF") && bytes.compare(8, 4, "WEBP") == 0) return "webp";
    return "";
}

_cold static std::vector<Piece> pieces_(const std::string& bytes, const std::string& kind)
{
    // every piece before the pixels of a jpeg, every chunk of a png / webp; a broken one ends the list
    std::vector<Piece> out;
    std::size_t at = kind == "png" ? PNG_HEAD : kind == "webp" ? RIFF_HEAD : 2;
    while (kind != "gif" && !kind.empty() && at + 4 <= bytes.size()) {
        Piece piece;
        piece.at = at;
        if (kind == "jpeg") {
            const unsigned char marker = static_cast<unsigned char>(bytes[at + 1]);
            if (static_cast<unsigned char>(bytes[at]) != 0xff || marker == 0xda || marker == 0xd9) break; // the pixels
            piece.name = bytes.substr(at + 1, 1);
            piece.data = at + 4;
            piece.size = 2 + number_(bytes, at + 2, 2, true);
            piece.length = piece.size < 4 ? 0 : piece.size - 4;
        } else {
            const bool png = kind == "png";
            piece.name = bytes.substr(png ? at + 4 : at, 4);
            piece.data = at + 8;
            piece.length = number_(bytes, png ? at : at + 4, 4, png);
            piece.size = 8 + piece.length + (png ? 4 : piece.length % 2);
        }
        if (piece.size < 4 || piece.data + piece.length > bytes.size() || at + piece.size > bytes.size() + 1) break;
        out.push_back(piece);
        at += piece.size;
    }
    return out;
}

_cold static bool private_piece_(const Piece& piece, const std::string& kind)
{
    if (kind == "jpeg") return piece.name == "\xe1" || piece.name == "\xed" || piece.name == "\xfe"; // EXIF / XMP, IPTC, comment
    if (kind == "png") return piece.name == "eXIf" || piece.name == "tEXt" || piece.name == "iTXt" || piece.name == "zTXt";
    return piece.name == "EXIF" || piece.name == "XMP ";
}

_cold static int orientation_(const std::string& bytes, const std::string& kind)
{
    // of its EXIF (a TIFF block, "Exif\0\0" before it in a jpeg), 1 when it has none
    for (const Piece& piece: pieces_(bytes, kind)) {
        if (!(kind == "jpeg" ? piece.name == "\xe1" : kind == "png" ? piece.name == "eXIf" : piece.name == "EXIF")) continue;
        std::string tiff = bytes.substr(piece.data, piece.length);
        if (tiff.starts_with(std::string("Exif\0\0", 6))) tiff.erase(0, 6);
        else if (kind == "jpeg") continue; // an XMP block
        const bool big = tiff.starts_with("MM");
        const std::size_t table = number_(tiff, 4, 4, big);
        for (std::uint32_t i = 0; i < number_(tiff, table, 2, big); ++i) {
            const std::size_t entry = table + 2 + 12 * static_cast<std::size_t>(i);
            if (number_(tiff, entry, 2, big) != 0x0112) continue;
            const int value = static_cast<int>(number_(tiff, entry + 8, 2, big));
            return value >= 1 && value <= 8 ? value : 1;
        }
    }
    return 1;
}

_cold static std::string turned_(const int orientation)
{
    // an EXIF block of one entry: the orientation
    std::string tiff("MM\0*\0\0\0\x08\0\x01\x01\x12\0\x03\0\0\0\x01\0\0\0\0\0\0\0\0", 26);
    tiff[19] = static_cast<char>(orientation);
    return tiff;
}

_cold static std::string big_(const std::uint32_t value, const int count)
{
    std::string out;
    for (int i = count - 1; i >= 0; --i) out += static_cast<char>((value >> (8U * static_cast<unsigned>(i))) & 0xffU);
    return out;
}

_cold static std::uint32_t crc_(const std::string& bytes)
{
    // of a png chunk (its name and content)
    std::uint32_t crc = 0xffffffffU;
    for (const char c: bytes) {
        crc ^= static_cast<unsigned char>(c);
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1U) ^ (0xedb88320U & (0U - (crc & 1U)));
    }
    return crc ^ 0xffffffffU;
}

/* function */
_cold cluster::PictureSize cluster::picture_size(const std::string& bytes)
{
    const std::string kind = kind_(bytes);
    cluster::PictureSize size;
    if (kind == "png") size = {static_cast<int>(number_(bytes, 16, 4, true)), static_cast<int>(number_(bytes, 20, 4, true))};
    if (kind == "gif") size = {static_cast<int>(number_(bytes, 6, 2, false)), static_cast<int>(number_(bytes, 8, 2, false))};
    for (const Piece& piece: pieces_(bytes, kind)) {
        const unsigned char marker = static_cast<unsigned char>(piece.name[0]);
        if (kind == "jpeg" && marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 && marker != 0xcc) // a start of frame
            size = {static_cast<int>(number_(bytes, piece.data + 3, 2, true)), static_cast<int>(number_(bytes, piece.data + 1, 2, true))};
        if (kind != "webp") continue;
        if (piece.name == "VP8X") size = {static_cast<int>(number_(bytes, piece.data + 4, 3, false)) + 1, static_cast<int>(number_(bytes, piece.data + 7, 3, false)) + 1};
        if (piece.name == "VP8 " && size.width == 0) size = {static_cast<int>(number_(bytes, piece.data + 6, 2, false) & 0x3fffU), static_cast<int>(number_(bytes, piece.data + 8, 2, false) & 0x3fffU)};
        if (piece.name == "VP8L" && size.width == 0) {
            const std::uint32_t both = number_(bytes, piece.data + 1, 4, false);
            size = {static_cast<int>(both & 0x3fffU) + 1, static_cast<int>((both >> 14U) & 0x3fffU) + 1};
        }
    }
    return orientation_(bytes, kind) >= 5 ? cluster::PictureSize{size.height, size.width} : size;
}

_cold bool cluster::picture_private(const std::string& bytes)
{
    const std::string kind = kind_(bytes);
    for (const Piece& piece: pieces_(bytes, kind))
        if (private_piece_(piece, kind)) return true;
    return false;
}

_cold std::string cluster::picture_clean(const std::string& bytes)
{
    const std::string kind = kind_(bytes);
    if (kind == "gif") return bytes;
    const std::vector<Piece> pieces = pieces_(bytes, kind);
    if (pieces.empty()) return ""; // not read: never told clean
    const int orientation = orientation_(bytes, kind);
    std::string out = bytes.substr(0, pieces.front().at);
    const std::function<void(void)> turn = [&out, &kind, orientation]() {
        const std::string tiff = turned_(orientation);
        if (kind == "jpeg") out += "\xff\xe1" + big_(static_cast<std::uint32_t>(tiff.size() + 8), 2) + std::string("Exif\0\0", 6) + tiff;
        if (kind == "png") out += big_(static_cast<std::uint32_t>(tiff.size()), 4) + "eXIf" + tiff + big_(crc_("eXIf" + tiff), 4);
        if (kind != "webp") return;
        out += "EXIF";
        for (int i = 0; i < 4; ++i) out += static_cast<char>((tiff.size() >> (8U * static_cast<unsigned>(i))) & 0xffU);
        out += tiff;
    };
    std::size_t end = pieces.front().at;
    bool turned = orientation == 1;
    for (const Piece& piece: pieces) {
        end = piece.at + piece.size;
        if (private_piece_(piece, kind)) continue;
        std::string whole = bytes.substr(piece.at, piece.size);
        if (piece.name == "VP8X" && whole.size() > 8) whole[8] = static_cast<char>((static_cast<unsigned char>(whole[8]) & ~0x0cU) | (orientation == 1 ? 0U : 0x08U)); // no XMP, EXIF when turned
        out += whole;
        if (!turned && kind == "png" && piece.name == "IHDR") {
            turn();
            turned = true;
        }
        if (!turned && kind == "jpeg" && piece.name == "\xe0") { // after the JFIF header
            turn();
            turned = true;
        }
    }
    if (!turned) turn();
    out += bytes.substr(std::min(end, bytes.size())); // the pixels
    if (kind == "webp") {
        const std::uint32_t size = static_cast<std::uint32_t>(out.size() - 8);
        for (int i = 0; i < 4; ++i) out[4 + static_cast<std::size_t>(i)] = static_cast<char>((size >> (8U * static_cast<unsigned>(i))) & 0xffU);
    }
    return out;
}
