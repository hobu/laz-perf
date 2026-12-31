/*
===============================================================================

  FILE:  readers.cpp

  CONTENTS:
    LAZ reader

  PROGRAMMERS:

    martin.isenburg@rapidlasso.com  -  http://rapidlasso.com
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

#include <algorithm>
#include <limits>
#include <string>

#include "readers.hpp"
#include "charbuf.hpp"
#include "decoder.hpp"
#include "decompressor.hpp"
#include "excepts.hpp"
#include "filestream.hpp"
#include "streams.hpp"
#include "vlr.hpp"

namespace lazperf
{
namespace reader
{

struct basic_file::Private
{
    Private() : head12(head14), head13(head14), compressed(false), current_chunk(nullptr)
    {}

    bool open(std::istream& f);
    uint64_t firstChunkOffset() const;
    void readPoint(char *out);
    [[noreturn]] void throwNoMoreChunks() const;
    bool loadHeader();
    uint64_t pointCount() const;
    void parseVLRs();
    bool extractVlr(const std::string& user_id, uint16_t record_id);
    std::vector<char> vlrData(const std::string& user_id, uint16_t record_id);
    void parseChunkTable();
    void validateHeader();

    std::istream *f {nullptr};
    std::unique_ptr<InFileStream> stream;
    header12& head12;
    header13& head13;
    header14 head14;
    bool compressed {false};
    las_decompressor::ptr pdecompressor;
    laz_vlr laz;
    chunk *current_chunk {nullptr};
    uint32_t chunk_point_num {0};
    std::vector<chunk> chunks;
    std::vector<vlr_index_rec> vlr_index;
};

struct mem_file::Private
{
    Private(char *buf, size_t count) : sbuf(buf, count), f(&sbuf)
    {}

    charbuf sbuf;
    std::istream f;
};

struct named_file::Private
{
    Private(const std::string& filename) : f(filename, std::ios::binary)
    {}

    ~Private()
    { close(); }


    void close()
    { f.close(); }

    std::ifstream f;
};

// reader::basic_file

bool basic_file::Private::open(std::istream& in)
{
    f = &in;
    //ABELL - move to loadHeader() in order to avoid the reset on InFileStream.
    stream.reset(new InFileStream(in));
    return loadHeader();
}

uint64_t basic_file::Private::firstChunkOffset() const
{
    // There is a chunk offset where the first point is supposed to be. The first
    // chunk follows that.
    return head12.point_offset + sizeof(uint64_t);
}

void basic_file::Private::readPoint(char *out)
{
    if (!compressed)
        stream->cb()(reinterpret_cast<unsigned char *>(out), head12.point_record_length);

    // read the next point
    else
    {
        if (!pdecompressor || chunk_point_num == current_chunk->count)
        {
            // The header can declare more points than the chunk table covers.
            chunk *next_chunk = current_chunk ? current_chunk + 1 : chunks.data();
            if (next_chunk == chunks.data() + chunks.size())
                throwNoMoreChunks();

            pdecompressor = build_las_decompressor(stream->cb(), head12.point_format_id,
                head12.ebCount());
            if (!pdecompressor)
                throw error("Unsupported point format " +
                    std::to_string(head12.pointFormat()) +
                    ". The supported formats are 0 to 3 and 6 to 8.");

            // reset chunk state
            current_chunk = next_chunk;
            chunk_point_num = 0;
        }

        pdecompressor->decompress(out);
        chunk_point_num++;
    }
}

void basic_file::Private::throwNoMoreChunks() const
{
    uint64_t count = 0;
    for (const chunk& c : chunks)
        count += c.count;

    // Either the file is bad or the caller has read more points than there are.
    if (count < pointCount())
        throw error("Can't read point: all " + std::to_string(chunks.size()) +
            " chunks have been read, but the header declares " + std::to_string(pointCount()) +
            " points.");
    throw error("Can't read point: all " + std::to_string(count) +
        " points in the file have been read.");
}

bool basic_file::Private::loadHeader()
{
    std::vector<char> buf(header14::Size);

    f->seekg(0);
    head12.read(*f);

    if (std::string(head12.magic, head12.magic + 4) != "LASF")
        throw error("Invalid LAS file. Incorrect magic number.");

    // If we're version 3 or 4, back up and do it again.
    if (head12.version.minor == 3)
    {
        f->seekg(0);
        head13.read(*f);
    }
    else if (head12.version.minor == 4)
    {
        f->seekg(0);
        head14.read(*f);
    }
    else if (head12.version.minor > 4)
        return false;

    // The extra byte count is what remains of the record after the standard fields. It's
    // negative if the record can't hold the fields of its point format.
    if (head12.ebCount() < 0)
        throw error("Point record length " + std::to_string(head12.point_record_length) +
            " is too short for point format " + std::to_string(head12.pointFormat()) +
            ", which needs at least " + std::to_string(baseCount(head12.point_format_id)) +
            " bytes.");

    if (head12.compressed())
        compressed = true;

    parseVLRs();

    if (compressed)
    {
        validateHeader();
        parseChunkTable();
    }

    // set the file pointer to the beginning of data to start reading
    // may have treaded past the EOL, so reset everything before we start reading
    f->clear();
    uint64_t offset = head12.point_offset;
    if (compressed)
        offset += sizeof(int64_t);
    f->seekg(offset);
    stream->reset();
    return true;
}


uint64_t basic_file::Private::pointCount() const
{
    if (head12.version.major > 1 || head12.version.minor > 3)
        return head14.point_count_14;
    return head12.point_count;
}


void basic_file::Private::parseVLRs()
{
    // move the pointer to the begining of the VLRs
    f->seekg(head12.header_size);

    // Search VLRs
    size_t count = 0;
    while (count < head12.vlr_count && f->good() && !f->eof())
    {
        vlr_header h = vlr_header::create(*f);
        vlr_index.emplace_back(h, f->tellg());

        // If we don't read the VLR, seek past it.
        if (!extractVlr(h.user_id, h.record_id))
            f->seekg(h.data_length, std::ios::cur); // jump forward
        count++;
    }

    // Search EVLRs
    if (head14.evlr_count && head14.evlr_offset != 0)
    {
        f->seekg(head14.evlr_offset);

        size_t count = 0;
        while (count < head14.evlr_count && f->good() && !f->eof())
        {
            evlr_header h = evlr_header::create(*f);

            // Stream offsets are signed. A larger length would move us backwards below.
            if (h.data_length > (uint64_t)(std::numeric_limits<int64_t>::max)())
                throw error("Invalid EVLR length: " + std::to_string(h.data_length) +
                    " bytes, but at most " +
                    std::to_string((std::numeric_limits<int64_t>::max)()) + " allowed.");
            vlr_index.emplace_back(h, f->tellg());

            // If we don't read the VLR, seek past it.
            if (!extractVlr(h.user_id, h.record_id))
                f->seekg(h.data_length, std::ios::cur); // jump forward
            count++;
        }
    }

    if (compressed && !laz.valid())
        throw error("Couldn't find LASZIP VLR");
}

bool basic_file::Private::extractVlr(const std::string& user_id, uint16_t record_id)
{
    // Extract LASzip VLR
    if (user_id == "laszip encoded" && record_id == 22204)
    {
        laz.read(*f);
        if ((head12.pointFormat() <= 5 && laz.compressor != 2) ||
                (head12.pointFormat() > 5 && laz.compressor != 3))
            throw error(std::string("Mismatch between point format of ") +
                    std::to_string(head12.pointFormat()) + " and compressor version of " +
                    std::to_string((int)laz.compressor) + ".");
        return true;
    }
    return false;
}

std::vector<char> basic_file::Private::vlrData(const std::string& user_id, uint16_t record_id)
{
    std::vector<char> data;

    // Go through the VLR index looking for the one we want. If we find it, seek to the data
    // location, read the data into the vector, then seek pack where we were.
    for (vlr_index_rec& rec : vlr_index)
        if (rec.user_id == user_id && rec.record_id == record_id)
        {
            // Reading points can leave the stream at EOF.
            f->clear();
            auto position = f->tellg();
            auto restore = [&]()
            {
                f->clear();
                f->seekg(position);
            };
            try
            {
                f->seekg(rec.byte_offset);
                data = readVlrData(*f, rec.data_length,
                    "VLR '" + user_id + "' " + std::to_string(record_id));
            }
            catch (...)
            {
                restore();
                throw;
            }
            restore();
            break;
        }
    return data;
}

void basic_file::Private::parseChunkTable()
{
    // Move to the begining of the data
    f->seekg(head12.point_offset);

    int64_t chunkoffset = 0;
    f->read((char*)&chunkoffset, sizeof(chunkoffset));
    if (!f->good())
        throw error("Couldn't read chunk table.");

    if (chunkoffset == -1)
        throw error("Chunk table offset == -1 is not supported at this time");
    if (chunkoffset < 0)
        throw error("Bad chunk table offset: " + std::to_string(chunkoffset) +
            ", but it can't be negative.");

    // Go to the chunk offset and read in the table
    f->seekg(chunkoffset);
    if (!f->good())
        throw error("Error reading chunk table.");

    // Now read in the chunk table
#pragma pack(push, 1)
    struct
    {
        uint32_t version;
        uint32_t chunk_count;
    } chunk_table_header;
#pragma pack(pop)

    f->read((char *)&chunk_table_header, sizeof(chunk_table_header));
    if (!f->good())
        throw error("Error reading chunk table.");

    if (chunk_table_header.version != 0)
        throw error("Bad chunk table. Invalid version.");

    if (chunk_table_header.chunk_count == 0)
    {
        if (pointCount() != 0)
            throw error("Missing chunk table.");

        return;
    }

    // chunk_count is read directly from the file and is attacker-controlled.
    // Validate it in 64-bit arithmetic before using it to size allocations: the
    // `chunk_count + 1` below would otherwise be evaluated in 32-bit unsigned
    // arithmetic, so a count of 0xFFFFFFFF wraps to 0, resizes the chunks vector
    // to zero elements, and the writes that follow land out of bounds. Every
    // chunk holds at least one point, except that a point-less file still writes
    // a single empty chunk, so a valid chunk count never exceeds pointCount + 1.
    uint64_t chunk_count = chunk_table_header.chunk_count;
    uint64_t max_chunks = pointCount();
    if (max_chunks < (std::numeric_limits<uint64_t>::max)())
        max_chunks++;
    if (chunk_count > max_chunks)
        throw error("Bad chunk table: " + std::to_string(chunk_count) + " chunks, but at most " +
            std::to_string(max_chunks) + " allowed for " + std::to_string(pointCount()) +
            " points.");

    // Don't trust the chunk count, as it's used to allocate the table. A chunk takes at least
    // a byte, except that there's a single empty chunk when there are no points. We've read
    // from chunkoffset, so we know that the file is really that large.
    int64_t data_size = (std::max)(chunkoffset - (int64_t)firstChunkOffset(), (int64_t)0);
    if (chunk_count > 1 && chunk_count > (uint64_t)data_size)
        throw error("Bad chunk table: " + std::to_string(chunk_count) + " chunks, but only " +
            std::to_string(data_size) + " bytes of compressed data.");

    // With a fixed chunk size, all the chunks but the last are full.
    if (!laz.variableChunks() && chunk_count - 1 > pointCount() / laz.chunk_size)
        throw error("Bad chunk table: " + std::to_string(chunk_count) + " chunks, but at most " +
            std::to_string(pointCount() / laz.chunk_size + 1) + " allowed for " +
            std::to_string(pointCount()) + " points in chunks of " +
            std::to_string(laz.chunk_size) + ".");

    // The point count comes from the file too, so it cannot be the only limit. Where
    // size_t is 32 bits (WASM), `chunk_count + 1` could still be truncated to 0 when
    // passed to resize().
    if (chunk_count >= chunks.max_size())
        throw error("Bad chunk table: " + std::to_string(chunk_count) + " chunks, but at most " +
            std::to_string(chunks.max_size() - 1) + " fit in memory.");

    // Allocate enough room for the chunk table plus one because of the crazy way that
    // the chunk table is written. Once it is fixed up, we resize back to the correct size.
    chunks.resize(chunk_count + 1);

    // decode the index out
    InFileStream fstream(*f);

    InCbStream stream(fstream.cb());
    decoders::arithmetic<InCbStream> decoder(stream);
    decompressors::integer decomp(32, 2);

    // start decoder
    decoder.readInitBytes();
    decomp.init();

    uint32_t prev_count = 0;
    uint32_t prev_offset = 0;
    uint64_t total_points = pointCount();
    chunks[0] = { 0, firstChunkOffset() };
    for (size_t i = 0; i < chunk_count; i++)
    {
        uint32_t count;

        if (laz.variableChunks())
        {
            count = decomp.decompress(decoder, prev_count, 0);
            prev_count = count;
        }
        else
        {
            // This is only true for the last chunk, because of the check above.
            if (total_points < laz.chunk_size)
                count = (uint32_t) total_points;
            else
            {
                count = laz.chunk_size;
                total_points -= laz.chunk_size;
            }
        }

        uint32_t offset = decomp.decompress(decoder, prev_offset, 1);
        prev_offset = offset;

        chunks[i].count = count;
        chunks[i + 1].offset = offset + chunks[i].offset;
    }

    // This discards the last offset, which we don't care about. The last count is
    // never filled in.
    chunks.resize(chunk_count);
}

void basic_file::Private::validateHeader()
{
    int bit_7 = (head12.point_format_id >> 7) & 1;
    int bit_6 = (head12.point_format_id >> 6) & 1;

    if (bit_7 == 1 && bit_6 == 1)
        throw error("Header bits indicate unsupported old-style compression.");
    if ((bit_7 ^ bit_6) == 0)
        throw error("Header indicates the file is not compressed.");
    head12.point_format_id &= 0x3f;
}


basic_file::basic_file() : p_(new Private)
{}

basic_file::~basic_file()
{}

bool basic_file::open(std::istream& f)
{
    return p_->open(f);
}

void basic_file::readPoint(char *out)
{
    p_->readPoint(out);
}

const header14& basic_file::header() const
{
    return p_->head14;
}

uint64_t basic_file::pointCount() const
{
    return p_->pointCount();
}

laz_vlr basic_file::lazVlr() const
{
    return p_->laz;
}

std::vector<char> basic_file::vlrData(const std::string& user_id, uint16_t record_id)
{
    return p_->vlrData(user_id, record_id);
}

// reader::mem_file

mem_file::mem_file(char *buf, size_t count) : p_(new Private(buf, count))
{
    if (!open(p_->f))
        throw error("Couldn't open mem_file as LAS/LAZ");
}

mem_file::~mem_file()
{}

// reader::generic_file

generic_file::~generic_file()
{}

generic_file::generic_file(std::istream& in)
{
    if (!open(in))
        throw error("Couldn't open generic_file as LAS/LAZ");
}

// reader::named_file

named_file::named_file(const std::string& filename) : p_(new Private(filename))
{
    if (!open(p_->f))
        throw error("Couldn't open named_file as LAS/LAZ");;
}

named_file::~named_file()
{}

void named_file::close()
{
    p_->close();
}

// Chunk decompressor

struct chunk_decompressor::Private
{
    las_decompressor::ptr pdecompressor;
    const unsigned char *buf;
    size_t size;
    size_t remaining;

    void getBytes(unsigned char *b, size_t len)
    {
        // We can't tell how large the chunk should be, only that it's larger than this.
        if (len > remaining)
            throw error("Unexpected end of chunk: at least " +
                std::to_string((uint64_t)(size - remaining) + len) + " bytes required, " +
                std::to_string(size) + " available.");
        remaining -= len;
        while (len--)
            *b++ = *buf++;
    }
};

chunk_decompressor::chunk_decompressor(int format, int ebCount, const char *srcbuf) :
    chunk_decompressor(format, ebCount, srcbuf, (std::numeric_limits<size_t>::max)())
{}

chunk_decompressor::chunk_decompressor(int format, int ebCount, const char *srcbuf,
    size_t srcsize) : p_(new Private)
{
    using namespace std::placeholders;

    if (ebCount < 0)
        throw error("Invalid extra byte count: " + std::to_string(ebCount) +
            ", but at least 0 required.");

    p_->buf = reinterpret_cast<const unsigned char *>(srcbuf);
    p_->size = srcsize;
    p_->remaining = srcsize;
    InputCb cb = std::bind(&Private::getBytes, p_.get(), _1, _2);
    p_->pdecompressor = build_las_decompressor(std::move(cb), format, ebCount);
    if (!p_->pdecompressor)
        throw error("Unsupported point format " + std::to_string(format) +
            ". The supported formats are 0 to 3 and 6 to 8.");
}

chunk_decompressor::~chunk_decompressor()
{}

void chunk_decompressor::decompress(char *outbuf)
{
    p_->pdecompressor->decompress(outbuf);
}

} // namespace reader
} // namespace lazperf

