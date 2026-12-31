/*
===============================================================================

  FILE:  io_tests.cpp

  CONTENTS:
    Factory to create dynamic compressors and decompressors

  PROGRAMMERS:

    uday.karan@gmail.com - Hobu, Inc.

  COPYRIGHT:

    (c) 2014, Uday Verma, Hobu, Inc.

    This is free software; you can redistribute and/or modify it under the
    terms of the Apache Public License 2.0 published by the Apache Software
    Foundation. See the COPYING file for more information.

    This software is distributed WITHOUT ANY WARRANTY and without even the
    implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

  CHANGE HISTORY:

===============================================================================
*/

#ifndef _WIN32
#pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

#include <functional>
#include <limits>
#include <memory>
#include <random>

#include "test_main.hpp"

#include <lazperf/excepts.hpp>
#include <lazperf/las.hpp>
#include <lazperf/readers.hpp>
#include <lazperf/writers.hpp>
#include <lazperf/vlr.hpp>
#include <lazperf/charbuf.hpp>
#include <lazperf/streams.hpp>

#include <cstdio>
#include <cstring>
#include <sstream>
#include "reader.hpp"
#include <stdio.h>

namespace lazperf
{

std::string makeTempFileName()
{
    std::string filename;
#ifdef _WIN32
    const char *fnTemplate = "fnXXXXXX";
    char name[9];
    strncpy(name, fnTemplate, 9);
    _mktemp_s(name, 9);
    char path[MAX_PATH];
    GetTempPath(MAX_PATH, path);
    filename = std::string(path) + name;
#else
    std::string s("/var/tmp/fnXXXXXX");
    mkstemp(const_cast<char *>(s.data()));
    filename = s;
#endif
    return filename;
}

// Run a function and return the message of the error it throws, or an empty string if it
// doesn't throw one.
template <typename Func>
std::string errorMessage(Func func)
{
    try
    {
        func();
    }
    catch (const error& e)
    {
        return e.what();
    }
    return "";
}

TEST(io_tests, io_structs_are_of_correct_size)
{
    EXPECT_EQ(header12::Size, 227u);
    EXPECT_EQ(header13::Size, 235u);
    EXPECT_EQ(header14::Size, 375u);
}

TEST(io_tests, can_report_invalid_magic)
{
    auto func = []() {
        reader::named_file f(testFile("point10-1.las.raw"));
    };
    EXPECT_THROW(func(), error);
}

TEST(io_tests, doesnt_throw_any_errors_for_valid_laz)
{
    auto func = []() {
        reader::named_file f(testFile("point10.las.laz"));
   };

   EXPECT_NO_THROW(func());
}

void dumpBytes(const char* b, size_t len) {
    for (size_t i = 0 ; i < len ; i ++) {
        printf("%02X ", (unsigned char)b[i]);

        if ((i+1) % 16 == 0)
            printf("\n");
    }
}


TEST(io_tests, parses_header_correctly)
{
    reader::named_file f(testFile("point10.las.laz"));
    const base_header& header = f.header();

    EXPECT_EQ(header.version.major, 1);
    EXPECT_EQ(header.version.minor, 2);

    EXPECT_EQ(header.creation.day, 113);
    EXPECT_EQ(header.creation.year, 2014);

    EXPECT_EQ(header.header_size, 227);
    EXPECT_EQ(header.point_offset, 1301u);

    EXPECT_EQ(header.vlr_count, 5u);

    EXPECT_EQ(header.point_format_id, 0);
    EXPECT_EQ(header.point_record_length, 20);

    EXPECT_DOUBLE_EQ(header.scale.x, 0.01);
    EXPECT_DOUBLE_EQ(header.scale.y, 0.01);
    EXPECT_DOUBLE_EQ(header.scale.z, 0.01);

    EXPECT_DOUBLE_EQ(header.offset.x, 0.0);
    EXPECT_DOUBLE_EQ(header.offset.y, 0.0);
    EXPECT_DOUBLE_EQ(header.offset.z, 0.0);

    EXPECT_DOUBLE_EQ(header.minx, 493994.87);
    EXPECT_DOUBLE_EQ(header.miny, 4877429.62);
    EXPECT_DOUBLE_EQ(header.minz, 123.93);

    EXPECT_DOUBLE_EQ(header.maxx, 494993.68);
    EXPECT_DOUBLE_EQ(header.maxy, 4878817.02);
    EXPECT_DOUBLE_EQ(header.maxz, 178.73);

    EXPECT_EQ(header.point_count, 1065u);
}

TEST(io_tests, parses_laszip_vlr_correctly)
{
    reader::named_file f(testFile("point10.las.laz"));
    laz_vlr vlr = f.lazVlr();

    auto check = [](const laz_vlr& vlr)
    {
        EXPECT_EQ(vlr.compressor, 2);
        EXPECT_EQ(vlr.coder, 0);

        EXPECT_EQ(vlr.ver_major, 2);
        EXPECT_EQ(vlr.ver_minor, 2);
        EXPECT_EQ(vlr.revision, 0);

        EXPECT_EQ(vlr.options, 0u);
        EXPECT_EQ(vlr.chunk_size, 50000u);

        EXPECT_EQ(vlr.num_points, -1);
        EXPECT_EQ(vlr.num_bytes, -1);

        EXPECT_EQ(vlr.items.size(), 1u);
        EXPECT_EQ(vlr.items[0].type, 6);
        EXPECT_EQ(vlr.items[0].size, 20);
        EXPECT_EQ(vlr.items[0].version, 2);
    };

    // Test deprecated functions.
    check(vlr);
    std::vector<char> vd = vlr.data();
    laz_vlr vlr2(vd.data());
    check(vlr2);
}

void testPoint(const lazperf::las::point10& p1, const lazperf::las::point10& p2)
{
    EXPECT_EQ(p1.x, p2.x);
    EXPECT_EQ(p1.y, p2.y);
    EXPECT_EQ(p1.z, p2.z);
    EXPECT_EQ(p1.intensity, p2.intensity);
    EXPECT_EQ(p1.return_number, p2.return_number);
    EXPECT_EQ(p1.number_of_returns_of_given_pulse,
        p2.number_of_returns_of_given_pulse);
    EXPECT_EQ(p1.scan_direction_flag, p2.scan_direction_flag);
    EXPECT_EQ(p1.edge_of_flight_line, p2.edge_of_flight_line);
    EXPECT_EQ(p1.classification, p2.classification);
    EXPECT_EQ(p1.scan_angle_rank, p2.scan_angle_rank);
    EXPECT_EQ(p1.user_data, p2.user_data);
    EXPECT_EQ(p1.point_source_ID, p2.point_source_ID);
}

void testPoint(const lazperf::las::gpstime& p1, const lazperf::las::gpstime& p2)
{
    EXPECT_EQ(p1.value, p2.value);
}

void testPoint(const lazperf::las::rgb& p1, const lazperf::las::rgb& p2)
{
    EXPECT_EQ(p1.r, p2.r);
    EXPECT_EQ(p1.g, p2.g);
    EXPECT_EQ(p1.b, p2.b);
}

void testPoint(unsigned char format, unsigned short pointLen, const char *p1, const char *p2)
{

    if (format > 4)
        return;

    testPoint(*(const las::point10 *)p1, *(const las::point10 *)p2);
    p1 += sizeof(las::point10);
    p2 += sizeof(las::point10);
    pointLen -= sizeof(las::point10);
    switch (format)
    {
    case 0:
        break;
    case 1:
        testPoint(*(const las::gpstime *)p1, *(const las::gpstime *)p2);
        p1 += sizeof(las::gpstime);
        p2 += sizeof(las::gpstime);
        pointLen -= sizeof(las::gpstime);
        break;
    case 2:
        testPoint(*(const las::rgb *)p1, *(const las::rgb *)p2);
        p1 += sizeof(las::rgb);
        p2 += sizeof(las::rgb);
        pointLen -= sizeof(las::rgb);
        break;
    case 3:
        testPoint(*(const las::gpstime *)p1, *(const las::gpstime *)p2);
        p1 += sizeof(las::gpstime);
        p2 += sizeof(las::gpstime);
        pointLen -= sizeof(las::gpstime);
        testPoint(*(const las::rgb *)p1, *(const las::rgb *)p2);
        p1 += sizeof(las::rgb);
        p2 += sizeof(las::rgb);
        pointLen -= sizeof(las::rgb);
        break;
    }

    // Check extra bytes
    while (pointLen--)
        EXPECT_EQ(*p1, *p2);
}

void compare(const std::string& compressed, const std::string& uncompressed)
{
    reader::named_file c(compressed);

    std::ifstream ucStream(uncompressed, std::ios::binary);
    if (!ucStream.good())
        FAIL() << "Unable to open uncompressed file '" << uncompressed << "'.";


    header12 header = header12::create(ucStream);
    ucStream.seekg(header.point_offset);
    unsigned short pointLen = header.point_record_length;

    char ucBuf[1000];
    char cBuf[1000];
    size_t pointCount = c.header().point_count;
    for (size_t i = 0; i < pointCount; ++i)
    {
        ucStream.read(ucBuf, pointLen);
        c.readPoint(cBuf);
        testPoint(header.point_format_id, pointLen, ucBuf, cBuf);
    }
}

void encode(const std::string& lasFilename, const std::string& lazFilename)
{
    std::ifstream lasStream(lasFilename, std::ios::binary);
    if (!lasStream.good())
        FAIL() << "Unable to open uncompressed file '" << lasFilename << "'.";

    header12 h = header12::create(lasStream);
    lasStream.seekg(h.point_offset);

    writer::named_file f(lazFilename, writer::named_file::config(h));
    std::vector<char> buf(1000);
    for (size_t i = 0; i < h.point_count; ++i)
    {
        lasStream.read(buf.data(), h.point_record_length);
        f.writePoint(buf.data());
    }
    f.close();
}

TEST(io_tests, decodes_single_chunk_files_correctly)
{
    compare(testFile("point10.las.laz"), testFile("point10.las"));
}

TEST(io_tests, rejects_overflowing_chunk_count)
{
    // GHSA-3vgq-j24r-ppc8: a crafted LAZ whose chunk-table header
    // declares chunk_count == 0xFFFFFFFF used to overflow `chunk_count + 1` in
    // 32-bit arithmetic, resize the chunk vector to 0, and write out of bounds.
    // Load a valid file, corrupt only the chunk_count field, and confirm the
    // reader rejects it instead of crashing.
    std::ifstream in(testFile("point10.las.laz"), std::ios::binary);
    std::vector<char> buf((std::istreambuf_iterator<char>(in)),
        std::istreambuf_iterator<char>());
    ASSERT_GT(buf.size(), 104u);

    // point_offset is a uint32 at byte 96 of the LAS header; the 8-byte chunk
    // table offset sits at point_offset, and the chunk-table header
    // (uint32 version, uint32 chunk_count) follows it.
    uint32_t point_offset;
    std::memcpy(&point_offset, buf.data() + 96, sizeof(point_offset));
    int64_t chunkoffset;
    std::memcpy(&chunkoffset, buf.data() + point_offset, sizeof(chunkoffset));
    ASSERT_GT(chunkoffset, 0);
    ASSERT_LT((size_t)chunkoffset + 8, buf.size());

    uint32_t overflow = 0xFFFFFFFFu;
    std::memcpy(buf.data() + chunkoffset + 4, &overflow, sizeof(overflow));

    auto func = [&]() {
        std::string s(buf.data(), buf.size());
        std::istringstream iss(s, std::ios::binary);
        reader::generic_file f(iss);
    };
    EXPECT_EQ(errorMessage(func), "Bad chunk table: 4294967295 chunks, but at most 1066 allowed "
        "for 1065 points.");
}

TEST(io_tests, charbuf_rejects_negative_positions)
{
    std::vector<char> v(64);

    charbuf in(v);
    std::istream is(&in);
    is.seekg(-16);
    EXPECT_TRUE(is.fail());

    charbuf out(v);
    std::ostream os(&out);
    os.seekp(-16);
    EXPECT_TRUE(os.fail());

    // A position before the buffer's own starting offset is also out of range.
    charbuf shifted(v, 100);
    std::istream ss(&shifted);
    ss.seekg(90);
    EXPECT_TRUE(ss.fail());
    ss.clear();
    ss.seekg(110);
    EXPECT_FALSE(ss.fail());
}

TEST(io_tests, charbuf_rejects_offsets_outside_of_buffer)
{
    const std::ios::off_type Max = (std::numeric_limits<std::ios::off_type>::max)();
    const std::ios::off_type Min = (std::numeric_limits<std::ios::off_type>::min)();
    std::vector<char> v(1000);

    for (std::ios::openmode mode : { std::ios::in, std::ios::out })
    {
        charbuf buf(v);
        EXPECT_EQ(buf.pubseekoff(400, std::ios::beg, mode), 400);
        EXPECT_EQ(buf.pubseekoff(-100, std::ios::cur, mode), 300);
        EXPECT_EQ(buf.pubseekoff(200, std::ios::cur, mode), 500);

        // The larger ones wrap around to a position in the buffer with 32-bit pointers.
        for (std::ios::off_type off : { (std::ios::off_type)501, ((std::ios::off_type)1 << 32) - 60,
            (std::ios::off_type)1 << 32, Max, (std::ios::off_type)-501, Min })
            EXPECT_EQ(buf.pubseekoff(off, std::ios::cur, mode), -1) << off;
        for (std::ios::off_type off : { (std::ios::off_type)1001,
            ((std::ios::off_type)1 << 32) + 10, Max, (std::ios::off_type)-1, Min })
        {
            EXPECT_EQ(buf.pubseekoff(off, std::ios::beg, mode), -1) << off;
            EXPECT_EQ(buf.pubseekoff(off, std::ios::end, mode), -1) << off;
        }

        // None of those moved it.
        EXPECT_EQ(buf.pubseekoff(0, std::ios::cur, mode), 500);
        EXPECT_EQ(buf.pubseekoff(500, std::ios::cur, mode), 1000);
        EXPECT_EQ(buf.pubseekoff(0, std::ios::end, mode), 1000);

        charbuf shifted(v, 100);
        EXPECT_EQ(shifted.pubseekoff(150, std::ios::beg, mode), 50);
        EXPECT_EQ(shifted.pubseekoff(99, std::ios::beg, mode), -1);
    }
}

TEST(io_tests, rejects_negative_chunk_table_offset)
{
    // GHSA-x4fx-c8p6-6589: a negative chunk table offset moved the read position to
    // before the start of the buffer passed to mem_file.
    std::ifstream in(testFile("point10.las.laz"), std::ios::binary);
    std::vector<char> buf((std::istreambuf_iterator<char>(in)),
        std::istreambuf_iterator<char>());
    ASSERT_GT(buf.size(), 104u);

    uint32_t point_offset;
    std::memcpy(&point_offset, buf.data() + 96, sizeof(point_offset));
    ASSERT_LT((size_t)point_offset + 8, buf.size());

    for (int64_t offset : { int64_t(-2), int64_t(-64), -(int64_t(1) << 60) })
    {
        std::memcpy(buf.data() + point_offset, &offset, sizeof(offset));
        EXPECT_EQ(errorMessage([&]() { reader::mem_file(buf.data(), buf.size()); }),
            "Bad chunk table offset: " + std::to_string(offset) +
            ", but it can't be negative.");
    }
}

TEST(io_tests, rejects_negative_evlr_offset)
{
    // The EVLR offset is unsigned in the header but becomes a signed stream position,
    // so a large value reached the same out-of-bounds seek as the chunk table offset.
    std::ifstream in(testFile("point-time-1.4.las.laz"), std::ios::binary);
    std::vector<char> buf((std::istreambuf_iterator<char>(in)),
        std::istreambuf_iterator<char>());
    ASSERT_GT(buf.size(), 375u);

    // In a LAS 1.4 header the EVLR offset is at byte 235 and the EVLR count at 243.
    int64_t offset = -64;
    uint32_t count = 1;
    std::memcpy(buf.data() + 235, &offset, sizeof(offset));
    std::memcpy(buf.data() + 243, &count, sizeof(count));
    EXPECT_THROW(reader::mem_file(buf.data(), buf.size()), error);
}

TEST(io_tests, memory_stream_rejects_reads_past_end)
{
    MemoryStream s;
    EXPECT_EQ(errorMessage([&]() { s.getByte(); }),
        "Unexpected end of compressed data: at least 1 bytes required, 0 available.");

    s.putByte(7);
    EXPECT_EQ(s.getByte(), 7);
    EXPECT_EQ(errorMessage([&]() { s.getByte(); }),
        "Unexpected end of compressed data: at least 2 bytes required, 1 available.");
}

TEST(io_tests, rejects_truncated_layer)
{
    // GHSA-x4fx-c8p6-6589: point formats 6 and up store each field in its own layer.
    // Decoding used to run off the end of a layer shorter than its points need.
    const std::string filename = makeTempFileName();
    const int count = 1000;
    {
        writer::named_file::config c({0.01, 0.01, 0.01}, {0.0, 0.0, 0.0});
        c.pdrf = 6;
        c.minor_version = 4;
        writer::named_file f(filename, c);

        std::mt19937 gen(42);
        std::uniform_int_distribution<int> dist(-100000, 100000);
        for (int i = 0; i < count; ++i)
        {
            las::point14 p;
            p.setX(dist(gen));
            p.setY(dist(gen));
            p.setZ(dist(gen));
            p.setReturnNum(1);
            p.setNumReturns(1);
            f.writePoint(reinterpret_cast<const char *>(&p));
        }
        f.close();
    }

    std::vector<char> buf;
    {
        std::ifstream in(filename, std::ios::binary);
        buf.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
    std::remove(filename.c_str());

    auto readAll = [&]()
    {
        reader::mem_file f(buf.data(), buf.size());
        char out[sizeof(las::point14)];
        for (int i = 0; i < count; ++i)
            f.readPoint(out);
    };
    EXPECT_NO_THROW(readAll());

    // The first chunk follows the 8-byte chunk table offset. It holds one raw point, the
    // point count and then the layer sizes, of which the XY layer is the first.
    uint32_t point_offset;
    std::memcpy(&point_offset, buf.data() + 96, sizeof(point_offset));
    const size_t xySizePos = point_offset + 8 + sizeof(las::point14) + 4;
    uint32_t xySize;
    std::memcpy(&xySize, buf.data() + xySizePos, sizeof(xySize));
    ASSERT_GT(xySize, 1000u);

    xySize = 4;
    std::memcpy(buf.data() + xySizePos, &xySize, sizeof(xySize));
    EXPECT_EQ(errorMessage(readAll),
        "Unexpected end of compressed data: at least 5 bytes required, 4 available.");
}

TEST(io_tests, rejects_reads_past_last_chunk)
{
    // The point count in the header can be larger than the number of points covered by the
    // chunk table. Reading on used to run past the end of the chunk list.
    const std::string filename = makeTempFileName();
    const int count = 300;
    {
        writer::named_file::config c({0.01, 0.01, 0.01}, {0.0, 0.0, 0.0}, 100);
        writer::named_file f(filename, c);
        for (int i = 0; i < count; ++i)
        {
            las::point10 p;
            p.x = i;
            f.writePoint(reinterpret_cast<const char *>(&p));
        }
        f.close();
    }

    std::vector<char> buf;
    {
        std::ifstream in(filename, std::ios::binary);
        buf.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
    std::remove(filename.c_str());

    // The point count is at byte 107 of the header.
    uint32_t declared = 1000;
    std::memcpy(buf.data() + 107, &declared, sizeof(declared));

    reader::mem_file f(buf.data(), buf.size());
    ASSERT_EQ(f.pointCount(), declared);

    las::point10 p;
    for (int i = 0; i < count; ++i)
    {
        f.readPoint(reinterpret_cast<char *>(&p));
        ASSERT_EQ(p.x, i);
    }
    // Keep failing if the caller tries again.
    for (int i = 0; i < 5; ++i)
        EXPECT_EQ(errorMessage([&]() { f.readPoint(reinterpret_cast<char *>(&p)); }),
            "Can't read point: all 3 chunks have been read, but the header declares 1000 "
            "points.");

    // The file is fine here, but the caller reads too many points.
    declared = count;
    std::memcpy(buf.data() + 107, &declared, sizeof(declared));
    reader::mem_file good(buf.data(), buf.size());
    for (int i = 0; i < count; ++i)
        good.readPoint(reinterpret_cast<char *>(&p));
    EXPECT_EQ(errorMessage([&]() { good.readPoint(reinterpret_cast<char *>(&p)); }),
        "Can't read point: all 300 points in the file have been read.");
}

TEST(io_tests, rejects_point_read_with_empty_chunk_table)
{
    reader::named_file f(testFile("no-points-1.3.laz"));
    std::vector<char> buf(f.header().point_record_length);
    for (int i = 0; i < 5; ++i)
        EXPECT_EQ(errorMessage([&]() { f.readPoint(buf.data()); }),
            "Can't read point: all 0 points in the file have been read.");
}

TEST(io_tests, extrabytes)
{
    // Total point length of 61 - 27 extra bytes
    compare(testFile("extrabytes.laz"), testFile("extrabytes.las"));
    std::string outLaz(makeTempFileName());
    encode(testFile("extrabytes.las"), outLaz);
    compare(outLaz, testFile("extrabytes.las"));
}

namespace
{

// Write a file of zeroed points and return its bytes so that a test can corrupt them.
std::vector<char> formatTestFile(int format, int minor, int count, unsigned chunkSize)
{
    writer::named_file::config c({ 1, 1, 1 }, { 0, 0, 0 }, chunkSize);
    c.pdrf = format;
    c.minor_version = minor;
    std::string filename = makeTempFileName();
    writer::named_file out(filename, c);
    std::vector<char> point(baseCount(format));
    for (int i = 0; i < count; ++i)
        out.writePoint(point.data());
    out.close();

    std::ifstream in(filename, std::ios::binary);
    std::vector<char> buf { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
    in.close();
    std::remove(filename.c_str());
    return buf;
}

} // unnamed namespace

TEST(io_tests, unsupported_point_formats_throw)
{
    for (int format : { 4, 5, 9, 10 })
    {
        // The format is at offset 104. The high bit marks the file as compressed.
        std::vector<char> buf = formatTestFile(format < 6 ? 0 : 6, 4, 2, DefaultChunkSize);
        buf[104] = (char)(0x80 | format);

        std::vector<char> point(100);
        reader::mem_file f(buf.data(), buf.size());
        const std::string message = "Unsupported point format " + std::to_string(format) +
            ". The supported formats are 0 to 3 and 6 to 8.";
        EXPECT_EQ(errorMessage([&]() { f.readPoint(point.data()); }), message);
        EXPECT_EQ(errorMessage([&]() { reader::chunk_decompressor(format, 0, buf.data()); }),
            message);
        EXPECT_EQ(errorMessage([&]() { writer::chunk_compressor(format, 0); }), message);
        EXPECT_EQ(errorMessage([&]() { formatTestFile(format, 4, 1, DefaultChunkSize); }),
            message);
    }
}

TEST(io_tests, chunk_decompressor_rejects_negative_extra_bytes)
{
    // Callers get the extra byte count by subtracting the size of the format from the point
    // record length, so a record that is too short makes it negative.
    const char buf[100] = {};
    for (int format : { 0, 1, 2, 3, 6, 7, 8 })
    {
        const std::string message = "Invalid extra byte count: -1, but at least 0 required.";
        EXPECT_EQ(errorMessage([&]() { reader::chunk_decompressor(format, -1, buf); }), message);
        EXPECT_EQ(errorMessage([&]() {
            reader::chunk_decompressor(format, -1, buf, sizeof(buf)); }), message);
        EXPECT_NO_THROW(reader::chunk_decompressor(format, 0, buf, sizeof(buf)));
        EXPECT_NO_THROW(reader::chunk_decompressor(format, 3, buf, sizeof(buf)));
    }
}

TEST(io_tests, rejects_point_records_shorter_than_format)
{
    // The point format is at offset 104 and the point record length at 105.
    auto setLength = [](std::vector<char>& buf, int length)
    {
        uint16_t val = (uint16_t)length;
        memcpy(buf.data() + 105, &val, sizeof(val));
    };

    for (int format : { 0, 1, 2, 3, 6, 7, 8 })
        for (unsigned chunkSize : { 0u, DefaultChunkSize })   // 0 is uncompressed
        {
            std::vector<char> buf = formatTestFile(format, 4, 2, chunkSize);
            const int size = baseCount(format);
            {
                std::vector<char> point(size);
                reader::mem_file f(buf.data(), buf.size());
                EXPECT_EQ(f.header().point_record_length, size);
                EXPECT_NO_THROW(f.readPoint(point.data()));
            }
            for (int length : { size - 1, 1, 0 })
            {
                setLength(buf, length);
                EXPECT_EQ(errorMessage([&]() { reader::mem_file(buf.data(), buf.size()); }),
                    "Point record length " + std::to_string(length) +
                    " is too short for point format " + std::to_string(format) +
                    ", which needs at least " + std::to_string(size) + " bytes.");
            }
        }

    // We don't know the size of formats we don't support, so they aren't checked.
    std::vector<char> buf = formatTestFile(0, 4, 2, 0);
    buf[104] = 4;
    setLength(buf, 10);
    EXPECT_NO_THROW(reader::mem_file(buf.data(), buf.size()));
}

TEST(io_tests, issue44)
{
    // First make sure that we work on the laszip encoded file.
    compare(testFile("1815.laz"), testFile("1815.las"));

    // Encode to a temp laz file and compare.
    std::string outLaz(makeTempFileName());
    encode(testFile("1815.las"), outLaz);
    compare(outLaz, testFile("1815.las"));
}

void checkExists(const std::string& filename) {
    std::ifstream f(filename, std::ios::binary);
    if (!f.good()) {
        std::stringstream sstr;
        sstr << "Could not open test file: " << filename << ", did you run the download-test-sets.sh script yet?";
        FAIL() << sstr.str();
    }

    f.close();
}


TEST(io_tests, can_open_large_files)
{
    checkExists(testFile("autzen_trim.laz"));

    {
        auto func = []() {
            reader::named_file f(testFile("autzen_trim.laz"));
        };

        EXPECT_NO_THROW(func());
    }
}

TEST(io_tests, can_decode_large_files)
{
    checkExists(testFile("autzen_trim.laz"));
    checkExists(testFile("autzen_trim.las"));

    {
        std::ifstream file(testFile("autzen_trim.laz"), std::ios::binary);
        reader::named_file f(testFile("autzen_trim.laz"));
        test::reader fin(testFile("autzen_trim.las"));

        size_t pointCount = f.header().point_count;

        EXPECT_EQ(pointCount, fin.count_);
        EXPECT_EQ(fin.count_, 110000u);

        struct pnt {
            las::point10 p;
            las::gpstime t;
            las::rgb c;
        };

        for (size_t i = 0; i < pointCount; i++)
        {
            pnt p1, p2;

            fin.record((char*)&p2);
            f.readPoint((char*)&p1);

            // Make sure the points match
            {
                const las::point10& p = p2.p;
                const las::point10& pout = p1.p;

                EXPECT_EQ(p.x, pout.x);
                EXPECT_EQ(p.y, pout.y);
                EXPECT_EQ(p.z, pout.z);
                EXPECT_EQ(p.intensity, pout.intensity);
                EXPECT_EQ(p.return_number, pout.return_number);
                EXPECT_EQ(p.number_of_returns_of_given_pulse, pout.number_of_returns_of_given_pulse);
                EXPECT_EQ(p.scan_direction_flag, pout.scan_direction_flag);
                EXPECT_EQ(p.edge_of_flight_line, pout.edge_of_flight_line);
                EXPECT_EQ(p.classification, pout.classification);
                EXPECT_EQ(p.scan_angle_rank, pout.scan_angle_rank);
                EXPECT_EQ(p.user_data, pout.user_data);
                EXPECT_EQ(p.point_source_ID, pout.point_source_ID);
            }

            // Make sure the gps time match
            EXPECT_EQ(p1.t.value, p2.t.value);

            // Make sure the colors match
            EXPECT_EQ(p1.c.r, p2.c.r);
            EXPECT_EQ(p1.c.g, p2.c.g);
            EXPECT_EQ(p1.c.b, p2.c.b);
        }
    }
}

TEST(io_tests, can_encode_large_files)
{
    checkExists(testFile("autzen_trim.laz"));
    checkExists(testFile("autzen_trim.las"));

    // write stuff to a temp file

    {
        // this is the format the autzen has points in
        struct point {
            las::point10 p;
            las::gpstime t;
            las::rgb c;
        };

        writer::named_file::config c({0.01, 0.01, 0.01}, {0.0, 0.0, 0.0});
        c.pdrf = 3;
        c.chunk_size = 0;
        writer::named_file f(makeTempFileName(), c);

        test::reader fin(testFile("autzen_trim.las"));

        size_t pointCount = fin.count_;
        point p;
        for (size_t i = 0 ; i < pointCount ; i ++) {
            fin.record((char*)&p);
            f.writePoint((char*)&p);
        }

        f.close();
    }
}


namespace
{

// Write a file of zeroed points and return its bytes so that a test can corrupt them.
std::vector<char> evlrTestFile(int format, int minor, int count, unsigned chunkSize)
{
    writer::named_file::config c({ 1, 1, 1 }, { 0, 0, 0 }, chunkSize);
    c.pdrf = format;
    c.minor_version = minor;
    std::string filename = makeTempFileName();
    writer::named_file out(filename, c);
    std::vector<char> point(baseCount(format));
    for (int i = 0; i < count; ++i)
        out.writePoint(point.data());
    out.close();

    std::ifstream in(filename, std::ios::binary);
    std::vector<char> buf { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
    in.close();
    std::remove(filename.c_str());
    return buf;
}

} // unnamed namespace

TEST(io_tests, rejects_evlr_that_seeks_backwards)
{
    std::vector<char> buf = evlrTestFile(6, 4, 0, 0);

    // Append an EVLR whose length is the size of an EVLR header, negated, and claim that
    // there are 20 of them.
    const uint64_t offset = buf.size();
    const uint32_t count = 20;
    const uint64_t length = (uint64_t)-evlr_header::Size;
    buf.resize(buf.size() + evlr_header::Size);
    memcpy(buf.data() + 235, &offset, sizeof(offset));
    memcpy(buf.data() + 243, &count, sizeof(count));
    memcpy(buf.data() + offset + 20, &length, sizeof(length));

    EXPECT_EQ(errorMessage([&]() { reader::mem_file(buf.data(), buf.size()); }),
        "Invalid EVLR length: 18446744073709551556 bytes, but at most 9223372036854775807 "
        "allowed.");
}

TEST(io_tests, variable_chunks)
{
    std::string fname = makeTempFileName();

    // this is the format the autzen has points in
    struct point {
        las::point10 p;
        las::gpstime t;
        las::rgb c;
    };

    checkExists(testFile("autzen_trim.las"));
    {

        writer::named_file::config c({0.01, 0.01, 0.01}, {0.0, 0.0, 0.0},
            laz_vlr::VariableChunkSize);
        c.pdrf = 3;
        writer::named_file f(fname, c);

        test::reader fin(testFile("autzen_trim.las"));

        std::mt19937 rd(12235234);
        std::uniform_int_distribution<uint32_t> dist(500, 10000);

        size_t chunksize = dist(rd);
        size_t pointCount = fin.count_;
        point p;
        for (size_t i = 0; i < pointCount; i++)
        {
            fin.record((char*)&p);
            f.writePoint((char*)&p);
            chunksize--;
            if (chunksize == 0)
            {
                f.newChunk();
                chunksize = dist(rd);
            }
        }
        f.close();
    }

    // Now read that back and make sure points match
    {
        reader::named_file f(fname);
        test::reader fin(testFile("autzen_trim.las"));

        size_t pointCount = fin.count_;

        for (size_t i = 0; i < pointCount; ++i)
        {
            point p1, p2;

            f.readPoint((char*)&p1);
            fin.record((char*)&p2);
            testPoint(3, sizeof(p1), (const char *)&p1, (const char *)&p2);
        }
    }
}


namespace
{

// Write a file of zeroed points and return its bytes so that a test can corrupt them.
std::vector<char> chunkTestFile(int format, int minor, int count, unsigned chunkSize)
{
    writer::named_file::config c({ 1, 1, 1 }, { 0, 0, 0 }, chunkSize);
    c.pdrf = format;
    c.minor_version = minor;
    std::string filename = makeTempFileName();
    writer::named_file out(filename, c);
    std::vector<char> point(baseCount(format));
    for (int i = 0; i < count; ++i)
        out.writePoint(point.data());
    out.close();

    std::ifstream in(filename, std::ios::binary);
    std::vector<char> buf { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
    in.close();
    std::remove(filename.c_str());
    return buf;
}

} // unnamed namespace

TEST(io_tests, chunk_count_is_limited_by_file_size)
{
    std::vector<char> buf = chunkTestFile(0, 2, 10, DefaultChunkSize);

    // Set the chunk and point counts to the same large value.
    uint32_t pointOffset;
    int64_t tableOffset;
    const uint32_t count = 50000000;
    memcpy(&pointOffset, buf.data() + 96, sizeof(pointOffset));
    memcpy(&tableOffset, buf.data() + pointOffset, sizeof(tableOffset));
    memcpy(buf.data() + 107, &count, sizeof(count));
    memcpy(buf.data() + tableOffset + 4, &count, sizeof(count));

    // The compressed data is between the table offset and the table.
    const int64_t size = tableOffset - pointOffset - 8;
    EXPECT_EQ(errorMessage([&]() { reader::mem_file(buf.data(), buf.size()); }),
        "Bad chunk table: 50000000 chunks, but only " + std::to_string(size) +
        " bytes of compressed data.");

    // A table that starts before the data leaves no room for any. Put it in the system
    // identifier, at byte 26 of the header.
    const uint32_t header[] = { 0, count };
    tableOffset = 26;
    memcpy(buf.data() + tableOffset, header, sizeof(header));
    memcpy(buf.data() + pointOffset, &tableOffset, sizeof(tableOffset));
    EXPECT_EQ(errorMessage([&]() { reader::mem_file(buf.data(), buf.size()); }),
        "Bad chunk table: 50000000 chunks, but only 0 bytes of compressed data.");
}

TEST(io_tests, chunk_count_is_limited_by_point_count_and_chunk_size)
{
    // Three chunks of 100 points.
    std::vector<char> buf = chunkTestFile(0, 2, 300, 100);
    auto open = [&](uint32_t points)
    {
        memcpy(buf.data() + 107, &points, sizeof(points));
        return errorMessage([&]() { reader::mem_file(buf.data(), buf.size()); });
    };

    EXPECT_EQ(open(300), "");
    EXPECT_EQ(open(201), "");
    // An empty chunk is allowed at the end.
    EXPECT_EQ(open(200), "");
    EXPECT_EQ(open(199), "Bad chunk table: 3 chunks, but at most 2 allowed for 199 points in "
        "chunks of 100.");
}

TEST(io_tests, compression_decompression_is_symmetric)
{
    std::string fname = makeTempFileName();

    // this is the format the autzen has points in
    struct point {
        las::point10 p;
        las::gpstime t;
        las::rgb c;
    };

    checkExists(testFile("autzen_trim.las"));
    {

        writer::named_file::config c({0.01, 0.01, 0.01}, {0.0, 0.0, 0.0});
        c.pdrf = 3;
        writer::named_file f(fname, c);

        test::reader fin(testFile("autzen_trim.las"));

        size_t pointCount = fin.count_;
        point p;
        for (size_t i = 0; i < pointCount; i++)
        {
            fin.record((char*)&p);
            f.writePoint((char*)&p);
        }

        f.close();
    }

    // Now read that back and make sure points match
    {
        reader::named_file f(fname);
        test::reader fin(testFile("autzen_trim.las"));

        size_t pointCount = fin.count_;

        for (size_t i = 0; i < pointCount; ++i)
        {
            point p1, p2;

            f.readPoint((char*)&p1);
            fin.record((char*)&p2);
            testPoint(3, sizeof(p1), (const char *)&p1, (const char *)&p2);
        }
    }
}

TEST(io_tests, can_decode_large_files_from_memory)
{
    checkExists(testFile("autzen_trim.laz"));
    checkExists(testFile("autzen_trim.las"));

    {
        std::ifstream file(testFile("autzen_trim.laz"), std::ios::binary);
        EXPECT_EQ(file.good(), true);

        file.ignore((std::numeric_limits<std::streamsize>::max)());
        std::streamsize file_size = file.gcount();
        file.clear();   //  Since ignore will have set eof.
        file.seekg(0, std::ios_base::beg);

        std::vector<char> buf(file_size);
        file.read(buf.data(), file_size);
        EXPECT_EQ(file.gcount(), file_size);
        file.close();

        reader::mem_file f(buf.data(), file_size);
        test::reader fin(testFile("autzen_trim.las"));

        size_t pointCount = f.header().point_count;

        EXPECT_EQ(pointCount, fin.count_);

        struct pnt {
            las::point10 p;
            las::gpstime t;
            las::rgb c;
        };

        for (size_t i = 0 ; i < pointCount ; i ++)
        {
            pnt p1, p2;

            f.readPoint((char*)&p1);
            fin.record((char*)&p2);
            testPoint(3, sizeof(p1), (const char *)&p1, (const char *)&p2);
        }
    }
}

// Fill a VLR from the buffer and return the error message, or an empty string if it worked.
template <typename Vlr>
std::string fillError(const std::vector<char>& buf)
{
    try
    {
        Vlr v;
        v.fill(buf.data(), buf.size());
    }
    catch (const error& e)
    {
        return e.what();
    }
    return "";
}

TEST(io_tests, vlr_fill_checks_buffer_size)
{
    std::vector<char> data = laz_vlr(3, 0, DefaultChunkSize).data();
    laz_vlr laz;
    EXPECT_NO_THROW(laz.fill(data.data(), data.size()));
    EXPECT_EQ(laz.items.size(), 3u);

    // Ask for more items than there are in the buffer.
    data[32] = 100;
    EXPECT_EQ(fillError<laz_vlr>(data),
        "Not enough bytes for LASzip VLR: 634 required, 52 available.");

    // One byte short of the fixed size of each record, and then the exact size.
    EXPECT_EQ(fillError<laz_vlr>(std::vector<char>(33)),
        "Not enough bytes for LASzip VLR: 34 required, 33 available.");
    EXPECT_EQ(fillError<laz_vlr>(std::vector<char>(34)), "");
    EXPECT_EQ(fillError<copc_info_vlr>(std::vector<char>(159)),
        "Not enough bytes for COPC info VLR: 160 required, 159 available.");
    EXPECT_EQ(fillError<copc_info_vlr>(std::vector<char>(160)), "");
    EXPECT_EQ(fillError<vlr_header>(std::vector<char>(53)),
        "Not enough bytes for VLR header: 54 required, 53 available.");
    EXPECT_EQ(fillError<vlr_header>(std::vector<char>(54)), "");
    EXPECT_EQ(fillError<evlr_header>(std::vector<char>(59)),
        "Not enough bytes for EVLR header: 60 required, 59 available.");
    EXPECT_EQ(fillError<evlr_header>(std::vector<char>(60)), "");
}

TEST(io_tests, writes_bbox_to_header)
{
    // First write a few points
    std::string filename(makeTempFileName());
    writer::named_file::config c({0.01, 0.01, 0.01}, {0.0, 0.0, 0.0});
    c.pdrf = 0;
    writer::named_file f(filename, c);

    las::point10 p1, p2;
    p1.x = 100; p2.x = 200;
    p1.y = -200; p2.y = -300;
    p1.z = 300; p2.z = -400;

    f.writePoint((char*)&p1);
    f.writePoint((char*)&p2);
    f.close();

    // Now check that the file has correct bounding box
    reader::named_file reader(filename);
    EXPECT_EQ(reader.header().minx, 1.0);
    EXPECT_EQ(reader.header().maxx, 2.0);
    EXPECT_EQ(reader.header().miny, -3.0);
    EXPECT_EQ(reader.header().maxy, -2.0);
    EXPECT_EQ(reader.header().minz, -4.0);
    EXPECT_EQ(reader.header().maxz, 3.0);
}

TEST(io_tests, chunk_decompressor_checks_buffer_size)
{
    for (int format : { 0, 1, 2, 3, 6, 7, 8 })
    {
        std::vector<char> point(baseCount(format));
        writer::chunk_compressor c(format, 0);
        for (int i = 0; i < 100; ++i)
        {
            point[0] = (char)(i * 37);
            c.compress(point.data());
        }
        std::vector<unsigned char> chunk = c.done();

        auto decompress = [&](size_t size)
        {
            // Use a buffer of exactly the size so that a sanitizer can see an overread.
            std::vector<char> buf(chunk.begin(), chunk.begin() + size);
            reader::chunk_decompressor d(format, 0, buf.data(), buf.size());
            for (int i = 0; i < 100; ++i)
                d.decompress(point.data());
        };
        EXPECT_NO_THROW(decompress(chunk.size()));

        // The base fields of the first point aren't compressed.
        EXPECT_EQ(errorMessage([&]() { decompress(10); }), "Unexpected end of chunk: at least " +
            std::to_string(format < 6 ? 20 : 30) + " bytes required, 10 available.");

        const std::string available = " " + std::to_string(chunk.size() - 1) + " available.";
        const std::string message = errorMessage([&]() { decompress(chunk.size() - 1); });
        EXPECT_NE(message.find(available), std::string::npos) << message;
        EXPECT_THROW(decompress(chunk.size() / 2), error);
    }
}

TEST(io_tests, issue22)
{
    std::string infile(testFile("classification.txt"));
    std::string tempfile(testFile("classification.laz"));

    std::ifstream ifs(infile);
    std::istream_iterator<int> it{ifs};
    std::vector<int> cls(it, std::istream_iterator<int>());

    writer::named_file::config c({0.01,0.01,0.01}, {0.0,0.0,0.0});
    writer::named_file out(tempfile, c);

    las::point10 p10;
    for(const int& cl : cls) {
        p10.classification = static_cast<unsigned char>(cl);
        out.writePoint((char *)&p10);
    }
    out.close();

    reader::named_file in(tempfile);

    EXPECT_EQ(in.header().point_count, cls.size());
    for (size_t i = 0; i < in.header().point_count; i++)
    {
        in.readPoint((char *)&p10);
        EXPECT_EQ(cls[i], p10.classification);
    }
    std::remove(tempfile.c_str());
}

namespace
{

// Write a file of zeroed points and return its bytes so that a test can corrupt them.
std::vector<char> vlrTestFile(int format, int minor, int count, unsigned chunkSize)
{
    writer::named_file::config c({ 1, 1, 1 }, { 0, 0, 0 }, chunkSize);
    c.pdrf = format;
    c.minor_version = minor;
    std::string filename = makeTempFileName();
    writer::named_file out(filename, c);
    std::vector<char> point(baseCount(format));
    for (int i = 0; i < count; ++i)
        out.writePoint(point.data());
    out.close();

    std::ifstream in(filename, std::ios::binary);
    std::vector<char> buf { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
    in.close();
    std::remove(filename.c_str());
    return buf;
}

} // unnamed namespace

TEST(io_tests, vlr_lengths_are_not_trusted)
{
    auto addEvlr = [](const std::string& user, uint64_t length)
    {
        std::vector<char> buf = vlrTestFile(6, 4, 0, 0);
        const uint64_t offset = buf.size();
        const uint32_t count = 1;
        memcpy(buf.data() + 235, &offset, sizeof(offset));
        memcpy(buf.data() + 243, &count, sizeof(count));

        evlr_header h { 0, user, 4, length, "" };
        std::vector<char> evlr = h.data();
        buf.insert(buf.end(), evlr.begin(), evlr.end());
        buf.resize(buf.size() + 10);
        return buf;
    };

    // Data that isn't in the file.
    std::vector<char> buf = addEvlr("foo", 1ULL << 40);
    reader::mem_file f(buf.data(), buf.size());
    EXPECT_EQ(errorMessage([&]() { f.vlrData("foo", 4); }),
        "Not enough bytes for VLR 'foo' 4: 1099511627776 required, 10 available.");

    buf = addEvlr("foo", 10);
    reader::mem_file f2(buf.data(), buf.size());
    EXPECT_EQ(f2.vlrData("foo", 4).size(), 10u);

    // The reader doesn't use the extra bytes VLR, so it's only read when asked for.
    buf = addEvlr("LASF_Spec", 0x80000000);
    reader::mem_file f3(buf.data(), buf.size());
    EXPECT_EQ(errorMessage([&]() { f3.vlrData("LASF_Spec", 4); }),
        "Not enough bytes for VLR 'LASF_Spec' 4: 2147483648 required, 10 available.");

    std::istringstream empty;
    EXPECT_EQ(errorMessage([&]() { eb_vlr::create(empty, -1); }),
        "Invalid extra bytes VLR length: -1 bytes, but at least 0 required.");
    EXPECT_EQ(errorMessage([&]() { wkt_vlr::create(empty, -1); }),
        "Invalid WKT VLR length: -1 bytes, but at least 0 required.");
}

TEST(io_tests, vlr_reads_throw_when_data_is_missing)
{
    // Each of these is one byte short.
    auto message = [](const std::vector<char>& data, std::function<void(std::istream&)> read)
    {
        std::istringstream good(std::string(data.begin(), data.end()));
        EXPECT_NO_THROW(read(good));
        std::istringstream bad(std::string(data.begin(), data.end() - 1));
        return errorMessage([&]() { read(bad); });
    };

    EXPECT_EQ(message(vlr_header{ 0, "foo", 4, 0, "" }.data(),
        [](std::istream& in) { vlr_header::create(in); }),
        "Not enough bytes for VLR header: 54 required, 53 available.");
    EXPECT_EQ(message(evlr_header{ 0, "foo", 4, 0, "" }.data(),
        [](std::istream& in) { evlr_header::create(in); }),
        "Not enough bytes for EVLR header: 60 required, 59 available.");
    EXPECT_EQ(message(laz_vlr(0, 0, 50000).data(),
        [](std::istream& in) { laz_vlr::create(in); }),
        "Not enough bytes for LASzip VLR items: 6 required, 5 available.");
    EXPECT_EQ(message(std::vector<char>(34),
        [](std::istream& in) { laz_vlr::create(in); }),
        "Not enough bytes for LASzip VLR: 34 required, 33 available.");
    EXPECT_EQ(message(std::vector<char>(192),
        [](std::istream& in) { eb_vlr::create(in, 192); }),
        "Not enough bytes for extra bytes VLR: 192 required, 191 available.");
    EXPECT_EQ(message(std::vector<char>(100),
        [](std::istream& in) { wkt_vlr::create(in, 100); }),
        "Not enough bytes for WKT VLR: 100 required, 99 available.");
    EXPECT_EQ(message(copc_info_vlr().data(),
        [](std::istream& in) { copc_info_vlr::create(in); }),
        "Not enough bytes for COPC info VLR: 160 required, 159 available.");

    // More data than is read at once.
    EXPECT_EQ(message(std::vector<char>(3 << 20),
        [](std::istream& in) { wkt_vlr::create(in, 3 << 20); }),
        "Not enough bytes for WKT VLR: 3145728 required, 3145727 available.");
}

TEST(io_tests, vlrIndex)
{
    reader::named_file f(testFile("point10.las.laz"));

    std::vector<char> vlr = f.vlrData("LASF_Projection", 34735);
    EXPECT_EQ(vlr.size(), 72u);
    vlr = f.vlrData("Foo", 34735);
    EXPECT_EQ(vlr.size(), 0u);
    vlr = f.vlrData("LASF_Projection", 25);
    EXPECT_EQ(vlr.size(), 0u);
    vlr = f.vlrData("LASF_Projection", 34737);
    EXPECT_EQ(vlr.size(), 28u);
    vlr = f.vlrData("liblas", 2112);
    EXPECT_EQ(vlr.size(), 640u);
}

/**
TEST(io_tests, fast)
{
    std::string dir = "/Users/acbell/nyc2/";
    std::string las = dir + "1.las";
    std::string laz = dir + "1.laz";
    compare(laz, las);
    std::string outLaz(makeTempFileName());
    for (int i = 0; i < 300; ++i)
        encode(las, outLaz);
    compare(outLaz, las);
}
**/

namespace
{

void pre_1_2_common_header_checks(const base_header& header)
{
  EXPECT_EQ(header.global_encoding, 0);
  EXPECT_EQ(header.version.major, 1);
  EXPECT_EQ(header.creation.day, 200);
  EXPECT_EQ(header.creation.year, 2023);
  EXPECT_EQ(header.header_size, 227);
  EXPECT_EQ(header.point_format_id, 0);
  EXPECT_EQ(header.point_record_length, 20);
  EXPECT_DOUBLE_EQ(header.scale.x, 1.0);
  EXPECT_DOUBLE_EQ(header.scale.y, 1.0);
  EXPECT_DOUBLE_EQ(header.scale.z, 1.0);
  EXPECT_DOUBLE_EQ(header.offset.x, 0.0);
  EXPECT_DOUBLE_EQ(header.offset.y, 0.0);
  EXPECT_DOUBLE_EQ(header.offset.z, 0.0);
  EXPECT_DOUBLE_EQ(header.minx, 1.0);
  EXPECT_DOUBLE_EQ(header.miny, 2.0);
  EXPECT_DOUBLE_EQ(header.minz, 3.0);
  EXPECT_DOUBLE_EQ(header.maxx, 1.0);
  EXPECT_DOUBLE_EQ(header.maxy, 2.0);
  EXPECT_DOUBLE_EQ(header.maxz, 3.0);
  EXPECT_EQ(header.point_count, 1);
}

void pre_1_2_common_point_checks(const las::point10& p10)
{
  EXPECT_DOUBLE_EQ(p10.x, 1.0);
  EXPECT_DOUBLE_EQ(p10.y, 2.0);
  EXPECT_DOUBLE_EQ(p10.z, 3.0);
  EXPECT_EQ(p10.intensity, 42);
  EXPECT_EQ(p10.return_number, 1);
  EXPECT_EQ(p10.number_of_returns_of_given_pulse, 1);
  EXPECT_EQ(p10.classification, 5);
  EXPECT_EQ(p10.scan_angle_rank, 7);
}

}

TEST(io_tests, can_read_1_0)
{
  for (const std::string filename : { "point10-1.0.las", "point10-1.0.laz" })
  {
    reader::named_file f(testFile(filename));
    const base_header& header = f.header();
    pre_1_2_common_header_checks(header);
    EXPECT_EQ(header.version.minor, 0);
    EXPECT_EQ(header.global_encoding, 0);

    las::point10 p10;
    f.readPoint(reinterpret_cast<char*>(&p10));
    pre_1_2_common_point_checks(p10);
    EXPECT_EQ(p10.user_data, 0);
  }
}

TEST(io_tests, can_read_1_1)
{
  for (const std::string filename : { "point10-1.1.las", "point10-1.1.laz" })
  {
    reader::named_file f(testFile(filename));
    const base_header& header = f.header();
    pre_1_2_common_header_checks(header);
    EXPECT_EQ(header.version.minor, 1);
    EXPECT_EQ(header.file_source_id, 1000);

    las::point10 p10;
    f.readPoint(reinterpret_cast<char*>(&p10));
    pre_1_2_common_point_checks(p10);
    EXPECT_EQ(p10.user_data, 13);
  }
}

TEST(io_tests, can_open_no_points_file)
{
    for (const std::string filename : { "no-points-1.3.las", "no-points-1.3.laz" })
    {
        reader::named_file f(testFile(filename));
        EXPECT_EQ(f.header().point_count, 0);
    }
}

TEST(io_tests, write_laz_with_no_points_and_read_back)
{
    const auto file_name = makeTempFileName();

    const writer::named_file::config c({ 0.01, 0.01, 0.01 }, { 0.0, 0.0, 0.0 });
    writer::named_file out(file_name, c);
    out.close();

    reader::named_file f(file_name);
    EXPECT_EQ(f.header().point_count, 0);
}

} // namespace lazperf
