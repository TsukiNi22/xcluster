/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file pictures.cpp

File Description:
##  The pictures of a prompt: their size and metadata read by
##  their bytes, the line the agent gets with them
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/session/Attachments.hpp"
#include "cluster/session/Pictures.hpp"
#include "cluster/config/Config.hpp"
#include <filesystem>
#include <iostream>
#include <unistd.h>
#include <string>

static int failures = 0;

static void check(const bool ok, const std::string& what, const int line)
{
    if (ok) return;
    ++failures;
    std::cerr << "FAIL session/pictures.cpp:" << line << " " << what << std::endl;
}

#define CHECK(condition) check((condition), #condition, __LINE__)

#define BYTES(text) std::string(text, sizeof(text) - 1)

// a jpeg of 4x2: JFIF, EXIF (orientation 6, a place), its frame, its pixels
static std::string jpeg_(void)
{
    const std::string tiff = BYTES("MM\0*\0\0\0\x08\0\x01\x01\x12\0\x03\0\0\0\x01\0\x06\0\0\0\0\0\0GPS-HERE");
    const std::string exif = BYTES("Exif\0\0") + tiff;
    return BYTES("\xff\xd8\xff\xe0\0\x04JF\xff\xe1\0") + static_cast<char>(exif.size() + 2) + exif
        + BYTES("\xff\xc0\0\x0b\x08\0\x02\0\x04\x01\x01\x11\0\xff\xda\0\x02pixels\xff\xd9");
}

// a png of 4x2 with a text in it
static std::string png_(void)
{
    return BYTES("\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR\0\0\0\x04\0\0\0\x02\x08\x02\0\0\0crc!\0\0\0\x08tEXtGPS-HERE") + BYTES("crc!\0\0\0\x03IDATabccrc!\0\0\0\0IENDcrc!");
}

int pictures_checks(void)
{
    // the size as shown, the place gone, the orientation kept
    CHECK(cluster::picture_size(jpeg_()).width == 2 && cluster::picture_size(jpeg_()).height == 4);
    CHECK(cluster::picture_private(jpeg_()));
    const std::string clean = cluster::picture_clean(jpeg_());
    CHECK(clean.find("GPS-HERE") == std::string::npos && clean.find("pixels") != std::string::npos);
    CHECK(cluster::picture_size(clean).width == 2 && cluster::picture_size(clean).height == 4);
    CHECK(cluster::picture_size(png_()).width == 4 && cluster::picture_size(png_()).height == 2);
    CHECK(cluster::picture_private(png_()));
    CHECK(cluster::picture_clean(png_()).find("GPS-HERE") == std::string::npos);
    CHECK(!cluster::picture_private(cluster::picture_clean(png_())));
    CHECK(cluster::picture_clean("not a picture").empty());
    CHECK(cluster::attach_sniff(BYTES("BM\x40\0\0\0\0\0\0\0\x36\0\0\0\x28\0\0\0\x01\0\0\0\x01\0\0\0\x01\0")) == "image/bmp");
    CHECK(cluster::attach_sniff("BM is how this text starts, on one line of it") == "text/plain");
    CHECK(cluster::attach_sniff(BYTES("\0\0\0\x18" "ftypheic\0\0\0\0")) == "image/heic");

    // the line of the agent: none without a picture, its source and size, never read back to the user
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("xc-pictures-" + std::to_string(::getpid()));
    cluster::Config config;
    config.attach.dir = folder.string();
    config.attach.stripExif = false; // no magick: stored as it is
    config.attach.maxPixels = 0;
    CHECK(cluster::attach_line({}).empty());
    const cluster::Attachment first = cluster::attach_store(config, "s1", "a b.png", png_(), "phone app");
    CHECK(cluster::attach_line({first.path}) == "<xcluster-attachments from=\"phone app\">#1 a_b.png 4x2 " + first.path + "</xcluster-attachments>");
    const cluster::Attachment second = cluster::attach_store(config, "s1", "c.png", png_());
    const std::string both = cluster::attach_line({first.path, second.path});
    CHECK(both.find("from=\"phone app, this computer\"") != std::string::npos && both.find("; #2 c.png 4x2 ") != std::string::npos);
    CHECK(cluster::attach_list(config, "s1").size() == 2);
    CHECK(cluster::attach_strip("look [Image #1]\n" + both) == "look [Image #1]");
    CHECK(cluster::attach_strip("no line here") == "no line here");
    CHECK(cluster::attach_line({cluster::attach_neutral(both)}).empty());
    CHECK(cluster::attach_strip(cluster::attach_neutral(both)) == cluster::attach_neutral(both));
    CHECK(cluster::attach_remove(config, "s1", first.id) && cluster::attach_line({first.path}).empty());

    // a place with no magick: dropped all the same
    config.attach.stripExif = true;
    const char* path = std::getenv("PATH");
    const std::string before = path ? path : "";
    (void)::setenv("PATH", folder.c_str(), 1);
    const cluster::Attachment third = cluster::attach_store(config, "s1", "d.jpg", jpeg_(), "web");
    (void)::setenv("PATH", before.c_str(), 1);
    CHECK(third.stripped && third.size == cluster::picture_clean(jpeg_()).size());
    std::filesystem::remove_all(folder);
    return failures;
}
