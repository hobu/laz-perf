/*
===============================================================================

  FILE:  lazperf_tests.cpp

  CONTENTS:


  PROGRAMMERS:

    uday.karan@gmail.com - Hobu, Inc.

  COPYRIGHT:

    (c) 2007-2014, martin isenburg, rapidlasso - tools to catch reality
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

#include "test_main.hpp"

#include <ctime>
#include <fstream>

#include <lazperf/encoder.hpp>
#include <lazperf/decoder.hpp>
#include <lazperf/writers.hpp>
#include <lazperf/las.hpp>

#include "reader.hpp"

using namespace lazperf;

TEST(lazperf_tests, packers_are_symmetric) {
	char buf[4];
	utils::pack(0xdeadbeaf, buf);
	unsigned int v = utils::unpack<unsigned int>(buf);
	EXPECT_EQ(v, 0xdeadbeaf);

	utils::pack(0xeadbeef, buf);
	v = utils::unpack<int>(buf);
	EXPECT_EQ(0xeadbeefu, v);

	utils::pack(0xbeef, buf);
	v = utils::unpack<unsigned short>(buf);
	EXPECT_EQ(0xbeefu, v);

	utils::pack(0xeef, buf);
	v = utils::unpack<short>(buf);
	EXPECT_EQ(0xeefu, v);
}


TEST(lazperf_tests, packers_canpack_gpstime) {

	{
		las::gpstime v((std::numeric_limits<int64_t>::max)());
		char buf[8];

		v.pack(buf);
		las::gpstime out(buf);

		EXPECT_EQ(v.value, out.value);
		EXPECT_EQ(std::equal(buf, buf + 8, (char *)&v.value), true);
	}

	{
		las::gpstime v((std::numeric_limits<int64_t>::min)());
		char buf[8];

		v.pack(buf);
		las::gpstime out(buf);

		EXPECT_EQ(v.value, out.value);
		EXPECT_EQ(std::equal(buf, buf + 8, (char *)&v.value), true);
	}
}

// The decoder's initial interval is [0, 0xFFFFFFFF), so a stream can't start with 0xFFFFFFFF.
// Accepting it let later symbols index past the end of the model tables.
TEST(lazperf_tests, decoder_rejects_invalid_initial_value)
{
    auto init = [](unsigned char last)
    {
        decoders::arithmetic<MemoryStream> decoder;
        for (int i = 0; i < 3; ++i)
            decoder.getInStream().putByte(0xFF);
        decoder.getInStream().putByte(last);
        try
        {
            decoder.readInitBytes();
        }
        catch (const error& e)
        {
            return std::string(e.what());
        }
        return std::string();
    };

    EXPECT_EQ(init(0xFE), "");
    EXPECT_EQ(init(0xFF), "Invalid compressed data: the stream starts with the value 4294967295, "
        "but the arithmetic decoder allows at most 4294967294.");
}

TEST(lazperf_tests, decoder_rejects_values_that_are_too_large)
{
    // Read a value from a stream that starts with the bytes and return the error message, or an
    // empty string if there's no error.
    auto read = [](std::vector<unsigned char> bytes, bool isShort)
    {
        bytes.resize(20);
        decoders::arithmetic<MemoryStream> decoder;
        decoder.getInStream().putBytes(bytes.data(), bytes.size());
        decoder.readInitBytes();
        try
        {
            if (isShort)
                decoder.readShort();
            else
                decoder.readByte();
        }
        catch (const error& e)
        {
            return std::string(e.what());
        }
        return std::string();
    };

    // The interval starts as 0xFFFFFFFF, so a short is the value divided by 0xFFFF, and a byte
    // is the value divided by 0xFFFFFF.
    EXPECT_EQ(read({ 0xFF, 0xFE, 0xFF, 0xFF }, true), "");
    EXPECT_EQ(read({ 0xFF, 0xFF, 0x00, 0x00 }, true),
        "Invalid compressed data: read the value 65536 where a 16-bit number was expected, "
        "which allows at most 65535.");
    EXPECT_EQ(read({ 0xFF, 0xFF, 0xFE, 0xFF }, false), "");
    EXPECT_EQ(read({ 0xFF, 0xFF, 0xFF, 0x00 }, false),
        "Invalid compressed data: read the value 256 where an 8-bit number was expected, "
        "which allows at most 255.");
}

TEST(lazperf_tests, packers_canpack_rgb) {

	las::rgb c(1<<15, 1<<14, 1<<13);
	char buf[6];

	c.pack(buf);
	las::rgb out(buf);

	EXPECT_EQ(c.r, out.r);
	EXPECT_EQ(c.g, out.g);
	EXPECT_EQ(c.b, out.b);

	EXPECT_EQ(std::equal(buf, buf+2, (char*)&c.r), true);
	EXPECT_EQ(std::equal(buf+2, buf+4, (char*)&c.g), true);
	EXPECT_EQ(std::equal(buf+4, buf+6, (char*)&c.b), true);
}

// Each GPS time can switch to another of the four time sequences. A file that did nothing but
// switch used to recurse once per switch and overflow the stack.
TEST(lazperf_tests, gpstime_sequence_switches_are_limited)
{
    auto decode = [](int switches)
    {
        MemoryStream s;
        OutCbStream out(s.outCb());
        encoders::arithmetic<OutCbStream> encoder(out);

        // The first point is stored raw.
        const unsigned char first[28] {};
        out.putBytes(first, sizeof(first));

        // The second has no changes to X, Y, Z or any other field before the GPS time.
        models::arithmetic changed(64);
        encoder.encodeSymbol(changed, 0);
        for (uint32_t contexts : { 2, 22, 20 })
        {
            compressors::integer xyz(32, contexts);
            xyz.init();
            xyz.compress(encoder, 0, 0, 0);
        }

        models::arithmetic model(6);
        for (int i = 0; i < switches; ++i)
            encoder.encodeSymbol(model, 3);
        encoder.encodeSymbol(model, 0);
        encoder.done();

        point_decompressor_1 decompressor(s.inCb());
        char buf[28];
        decompressor.decompress(buf);
        decompressor.decompress(buf);
        for (char c : buf)
            EXPECT_EQ(c, 0);
    };

    EXPECT_NO_THROW(decode(1));
    EXPECT_NO_THROW(decode(3));
    for (int switches : { 4, 1000000 })
    {
        std::string message;
        try
        {
            decode(switches);
        }
        catch (const error& e)
        {
            message = e.what();
        }
        EXPECT_EQ(message, "Too many GPS time sequence switches than allowed");
    }
}

TEST(lazperf_tests, las_structs_are_of_correct_size)
{
	EXPECT_EQ(sizeof(las::point10), 20u);
	EXPECT_EQ(sizeof(las::gpstime), 8u);
	EXPECT_EQ(sizeof(las::rgb), 6u);
}



TEST(lazperf_tests, memory_stream_copy_allocates_as_it_reads)
{
    // A source with 3,000,000 bytes.
    size_t pos = 0;
    InCbStream in([&pos](unsigned char *buf, size_t size)
    {
        if (pos + size > 3000000)
            throw error("Unexpected end of file.");
        for (size_t i = 0; i < size; ++i)
            buf[i] = (unsigned char)(pos++ % 251);
    });

    MemoryStream good;
    good.copy(in, 2500000);
    ASSERT_EQ(good.buffer().size(), 2500000u);
    for (size_t i = 0; i < good.buffer().size(); ++i)
        ASSERT_EQ(good.buffer()[i], i % 251);

    pos = 0;
    MemoryStream bad;
    EXPECT_THROW(bad.copy(in, 1 << 30), error);
    EXPECT_LT(bad.buffer().capacity(), 1u << 24);
}

TEST(lazperf_tests, correctly_packs_unpacks_point10) {

	for (int i = 0 ; i < 1000 ; i ++) {
		las::point10 p;

		p.x = i;
		p.y = i + 1000;
		p.z = i + 10000;

		p.intensity = (short)i + (1<14);
		p.return_number =  i & 0x7;
		p.number_of_returns_of_given_pulse = (i + 4) & 0x7;
		p.scan_angle_rank = i & 1;
		p.edge_of_flight_line = (i+1) & 1;
		p.classification = (i + (1 << 7)) % (1 << 8);
		p.scan_angle_rank = i % (1 << 7);
		p.user_data = (i + 64) % (1 << 7);
		p.point_source_ID = (short)i;

		char buf[sizeof(las::point10)];
		p.pack(buf);

		// Now unpack it back
		//
		las::point10 pout(buf);

		// Make things are still sane
		EXPECT_EQ(pout.x, p.x);
		EXPECT_EQ(pout.y, p.y);
		EXPECT_EQ(pout.z, p.z);

		EXPECT_EQ(pout.intensity, p.intensity);
		EXPECT_EQ(pout.return_number, p.return_number);
		EXPECT_EQ(pout.number_of_returns_of_given_pulse, p.number_of_returns_of_given_pulse);
		EXPECT_EQ(pout.scan_angle_rank, p.scan_angle_rank);
		EXPECT_EQ(pout.edge_of_flight_line, p.edge_of_flight_line);
		EXPECT_EQ(pout.classification, p.classification);
		EXPECT_EQ(pout.scan_angle_rank, p.scan_angle_rank);
		EXPECT_EQ(pout.user_data, p.user_data);
		EXPECT_EQ(pout.point_source_ID, p.point_source_ID);
	}
}

TEST(lazperf_tests, point10_enc_dec_is_sym)
{
    const int N = 100000;

    MemoryStream s;
    point_compressor_0 compressor(s.outCb(), 0);

    for (int i = 0 ; i < N; i ++) {
        las::point10 p;

        p.x = i;
        p.y = i + 1000;
        p.z = i + 10000;

        p.intensity = (i + (1<14)) % (1 << 16);
        p.return_number =  i & 0x7;
        p.number_of_returns_of_given_pulse = (i + 4) & 0x7;
        p.scan_direction_flag = i & 1;
        p.edge_of_flight_line = (i+1) & 1;
        p.classification = (i + (1 << 7)) % (1 << 8);
        p.scan_angle_rank = i % (1 << 7);
        p.user_data = (i + 64) % (1 << 7);
        p.point_source_ID = i % (1 << 16);

        char buf[sizeof(las::point10)];
        p.pack(buf);
        compressor.compress(buf);
    }
    compressor.done();

    point_decompressor_0 decompressor(s.inCb(), 0);

    char buf[sizeof(las::point10)];
    for (int i = 0 ; i < N ; i ++) {
        decompressor.decompress((char *)buf);

        las::point10 p(buf);

        EXPECT_EQ(p.x, i);
        EXPECT_EQ(p.y, i + 1000);
        EXPECT_EQ(p.z, i + 10000);

        EXPECT_EQ(p.intensity, (i + (1<14)) % (1 << 16));
        EXPECT_EQ(p.return_number,  i & 0x7);
        EXPECT_EQ(p.number_of_returns_of_given_pulse, (i + 4) & 0x7);
        EXPECT_EQ(p.scan_direction_flag, i & 1);
        EXPECT_EQ(p.edge_of_flight_line, (i+1) & 1);
        EXPECT_EQ(p.classification, (i + (1 << 7)) % (1 << 8));
        EXPECT_EQ(p.scan_angle_rank, i % (1 << 7));
        EXPECT_EQ(p.user_data, (i + 64) % (1 << 7));
        EXPECT_EQ(p.point_source_ID, i % (1 << 16));
    }
}

void printPoint(const lazperf::las::point10& p) {
	printf("x: %i, y: %i, z: %i, i: %u, rn: %i, nor: %i, sdf: %i, efl: %i, c: %i, "
		   "sar: %i, ud: %i, psid: %i\n",
		   p.x, p.y, p.z,
		   p.intensity, p.return_number, p.number_of_returns_of_given_pulse,
		   p.scan_direction_flag, p.edge_of_flight_line,
		   p.classification, p.scan_angle_rank, p.user_data, p.point_source_ID);
}

void printBytes(const unsigned char *bytes, size_t len) {
	for (size_t i = 0 ; i < len ; i ++) {
		printf("%02X ", bytes[i]);
		if ((i+1) % 16 == 0)
			printf("\n");
	}

	printf("\n");
}

TEST(lazperf_tests, can_compress_decompress_real_data) {

	std::ifstream f(testFile("point10-1.las.raw"), std::ios::binary);
	if (!f.good())
		FAIL() << "Raw LAS file not available.";

	las::point10 pnt;

	MemoryStream s;
    point_compressor_0 compressor(s.outCb(), 0);

    std::vector<las::point10> points;
	while(!f.eof()) {
		f.read((char *)&pnt, sizeof(pnt));
		compressor.compress((const char*)&pnt);

		points.push_back(pnt);
	}
	compressor.done();

	f.close();

    point_decompressor_0 decompressor(s.inCb(), 0);

	for (size_t i = 0 ; i < points.size() ; i ++) {
		char buf[sizeof(las::point10)];
		las::point10 pout;
		decompressor.decompress((char *)buf);

		pout.unpack(buf);

		// Make sure all fields match
		las::point10& p = points[i];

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
}


TEST(lazperf_tests, can_decode_laszip_buffer) {

	std::ifstream f(testFile("point10-1.las.laz.raw"), std::ios::binary);
	if (!f.good())
		FAIL() << "Raw LAZ file not available.";

	f.seekg(0, std::ios::end);
	size_t fileSize = (size_t)f.tellg();
	f.seekg(0);

    MemoryStream s;

	// Read all of the file data in one go
	s.buf.resize(fileSize);
	f.read((char*)&s.buf[0], fileSize);

	f.close();

	// start decoding our data, while we do that open the raw las file for comparison

    point_decompressor_0 decompressor(s.inCb(), 0);

	// open raw las point stream
	std::ifstream fin(testFile("point10-1.las.raw"), std::ios::binary);
	if (!fin.good())
		FAIL() << "Raw LAS file not available.";

	fin.seekg(0, std::ios::end);
	size_t count = (size_t)fin.tellg() / sizeof(las::point10);
	fin.seekg(0);

	while(count --) {
		las::point10 p, pout;

		fin.read((char *)&p, sizeof(p));

		// decompress record
		//
		decompressor.decompress((char*)&pout);

		// make sure they match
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

	fin.close();
}

void matchSets(const std::string& lasRaw, const std::string& lazRaw)
{
	std::ifstream f(lasRaw, std::ios::binary);
	if (!f.good())
		FAIL() << "Raw LAS file not available.";

	las::point10 pnt;
	f.seekg(0, std::ios::end);
	size_t count = (size_t)f.tellg() / sizeof(las::point10);
	f.seekg(0);

    MemoryStream s;

    point_compressor_0 comp(s.outCb(), 0);

	while(count --) {
		f.read((char *)&pnt, sizeof(pnt));
		comp.compress((const char*)&pnt);
	}

	comp.done();
	f.close();


	// now open compressed data file
	std::ifstream fc(lazRaw, std::ios::binary);
	if (!fc.good())
		FAIL() << "Raw LAZ file not available.";

	// Make sure things match
	for (size_t i = 0 ; i < s.buf.size() && !fc.eof() ; i ++) {
		EXPECT_EQ(s.buf[i], fc.get());
	}

	fc.close();
}

TEST(lazperf_tests, binary_matches_laszip) {
	matchSets(testFile("point10-1.las.raw"), testFile("point10-1.las.laz.raw"));
}


TEST(lazperf_tests, dynamic_compressor_works) {

	const std::string lasRaw = testFile("point10-1.las.raw");
	const std::string lazRaw = testFile("point10-1.las.laz.raw");

    MemoryStream s;

	las_compressor::ptr pcompressor = build_las_compressor(s.outCb(), 0);

	std::ifstream f(lasRaw, std::ios::binary);
	if (!f.good())
		FAIL() << "Raw LAS file not available.";

	las::point10 pnt;
	f.seekg(0, std::ios::end);
	size_t count = (size_t)f.tellg() / sizeof(las::point10);
	f.seekg(0);

	while(count --) {
		f.read((char *)&pnt, sizeof(pnt));
		pcompressor->compress((char *)&pnt);
	}

	// flush encoder
    pcompressor->done();
	f.close();


	// now open compressed data file
	std::ifstream fc(lazRaw, std::ios::binary);
	if (!fc.good())
		FAIL() << "Raw LAZ file not available.";

	// Make sure things match
	for (size_t i = 0 ; i < s.buf.size() && !fc.eof() ; i ++) {
		EXPECT_EQ(s.buf[i], fc.get());
	}

	fc.close();
}


TEST(lazperf_tests, empty_file_write) {

    writer::named_file::config c({0.01,0.01,0.01}, {0.0,0.0,0.0});
    writer::named_file out(testFile("no-points.laz"), c);
    out.close();
}
TEST(lazperf_tests, dynamic_decompressor_can_decode_laszip_buffer) {

	std::ifstream f(testFile("point10-1.las.laz.raw"), std::ios::binary);
	if (!f.good())
		FAIL() << "Raw LAZ file not available.";

	f.seekg(0, std::ios::end);
	size_t fileSize = (size_t)f.tellg();
	f.seekg(0);

    MemoryStream s;

	// Read all of the file data in one go
	s.buf.resize(fileSize);
	f.read((char*)&s.buf[0], fileSize);

	f.close();

	// start decoding our data, while we do that open the raw las file for comparison

    las_decompressor::ptr pdecomp = build_las_decompressor(s.inCb(), 0);

	// open raw las point stream
	std::ifstream fin(testFile("point10-1.las.raw"), std::ios::binary);
	if (!fin.good())
		FAIL() << "Raw LAS file not available.";

	fin.seekg(0, std::ios::end);
	size_t count = (size_t)fin.tellg() / sizeof(las::point10);
	fin.seekg(0);

	while(count --) {
		las::point10 p, pout;

		fin.read((char *)&p, sizeof(p));

		// decompress record
		//
		pdecomp->decompress((char*)&pout);

		// make sure they match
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

	fin.close();
}

TEST(lazperf_tests, can_encode_match_laszip_point10time)
{
	test::reader laz(testFile("point-time.las.laz"));
    test::reader las(testFile("point-time.las"));

    MemoryStream s;

	point_compressor_1 comp(s.outCb());

	struct {
		las::point10 p;
		las::gpstime t;
	} p;

	for (unsigned int i = 0 ; i < las.count_ ; i ++) {
		las.record((char*)&p);
		comp.compress((char*)&p);
	}
	comp.done();

	laz.skip(8); // jump past the chunk table offset
	for (size_t i = 0 ; i < s.buf.size(); i ++) {
		EXPECT_EQ(s.buf[i], laz.byte());
	}
}

TEST(lazperf_tests, can_encode_match_laszip_point10color)
{
	test::reader laz(testFile("point-color.las.laz"));
    test::reader las(testFile("point-color.las"));

    MemoryStream s;

    point_compressor_2 comp(s.outCb());

#pragma pack(push, 1)
	struct {
		las::point10 p;
		las::rgb c;
	} p;
#pragma pack(pop)

	for (unsigned int i = 0 ; i < las.count_ ; i ++) {
		las.record((char*)&p);
//		std::cout << "i = " << i << ", c: " << p.c.r << ", " << p.c.g << ", " << p.c.b << std::endl;
		comp.compress((char*)&p);
	}
	comp.done();

//	std::cout << "buffer size: " << s.buf.size() << std::endl;

	laz.skip(8); // jump past the chunk table offset
	for (size_t i = 0 ; i < (std::min)(30u, (unsigned int)s.buf.size()); i ++) {
		EXPECT_EQ(s.buf[i], laz.byte());
	}
}

TEST(lazperf_tests, can_encode_match_laszip_point10timecolor)
{
	test::reader laz(testFile("point-color-time.las.laz"));
    test::reader las(testFile("point-color-time.las"));


	MemoryStream s;
    point_compressor_3 comp(s.outCb());

#pragma pack(push, 1)
	struct {
		las::point10 p;
		las::gpstime t;
		las::rgb c;
	} p;
#pragma pack(pop)

	for (unsigned int i = 0 ; i < las.count_ ; i ++)
    {
		las.record((char*)&p);
		comp.compress((char*)&p);
	}
	comp.done();

	laz.skip(8); // jump past the chunk table offset
	for (size_t i = 0 ; i < (std::min)(30u, (unsigned int)s.buf.size()); i ++) {
		EXPECT_EQ(s.buf[i], laz.byte());
	}
}

TEST(lazperf_tests, point_10_intensity)
{
    MemoryStream s;

    point_compressor_0 comp(s.outCb());

	std::array<las::point10, 7> points;
	points[0].intensity = 257;
	points[1].intensity = 0;
	points[2].intensity = 0;
	points[3].intensity = 0;
	points[4].intensity = 257;
	points[5].intensity = 257;
	points[6].intensity = 514;

	for (const las::point10& point : points)
		comp.compress((const char*)&point);
	comp.done();

    point_decompressor_0 decomp(s.inCb());

	las::point10 decompressedPoint;
	for (const las::point10 &point : points)
	{
		decomp.decompress((char *)&decompressedPoint);
		EXPECT_EQ(point.intensity, decompressedPoint.intensity);
	}
}
