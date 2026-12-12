// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/avi.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace ircam::avi {
namespace {

constexpr std::uint32_t kRIFF = fourcc('R', 'I', 'F', 'F');
constexpr std::uint32_t kLIST = fourcc('L', 'I', 'S', 'T');
constexpr std::uint32_t kAVI = fourcc('A', 'V', 'I', ' ');
constexpr std::uint32_t kAVIX = fourcc('A', 'V', 'I', 'X');
constexpr std::uint32_t kHdrl = fourcc('h', 'd', 'r', 'l');
constexpr std::uint32_t kStrl = fourcc('s', 't', 'r', 'l');
constexpr std::uint32_t kMovi = fourcc('m', 'o', 'v', 'i');
constexpr std::uint32_t kRec = fourcc('r', 'e', 'c', ' ');
constexpr std::uint32_t kOdml = fourcc('o', 'd', 'm', 'l');
constexpr std::uint32_t kInfo = fourcc('I', 'N', 'F', 'O');
constexpr std::uint32_t kAvih = fourcc('a', 'v', 'i', 'h');
constexpr std::uint32_t kStrh = fourcc('s', 't', 'r', 'h');
constexpr std::uint32_t kStrf = fourcc('s', 't', 'r', 'f');
constexpr std::uint32_t kIndx = fourcc('i', 'n', 'd', 'x');
constexpr std::uint32_t kDmlh = fourcc('d', 'm', 'l', 'h');
constexpr std::uint32_t kIdx1 = fourcc('i', 'd', 'x', '1');
constexpr std::uint32_t kJunk = fourcc('J', 'U', 'N', 'K');
constexpr std::uint32_t kIsft = fourcc('I', 'S', 'F', 'T');
constexpr std::uint32_t kVids = fourcc('v', 'i', 'd', 's');
constexpr std::uint32_t kVideoChunk = fourcc('0', '0', 'd', 'c');
constexpr std::uint32_t kStdIndex = fourcc('i', 'x', '0', '0');

constexpr std::uint32_t kMasterIndexEntries = 256;  // FFmpeg AVI_MASTER_INDEX_SIZE
constexpr std::uint32_t kSuperIndexBytes = 24 + kMasterIndexEntries * 16;
constexpr std::uint32_t kOdmlBytes = 4 + 8 + 248;   // "odml" + dmlh chunk (FFmpeg reserves the same)

std::uint16_t le16(const std::uint8_t* p) { return std::uint16_t(p[0] | p[1] << 8); }
std::uint32_t le32(const std::uint8_t* p) {
    return std::uint32_t(p[0]) | std::uint32_t(p[1]) << 8 | std::uint32_t(p[2]) << 16 | std::uint32_t(p[3]) << 24;
}

void setError(std::string* error, const char* message) {
    if (error) *error = message;
}

// Chunk ids "NNdc"/"NNdb" of stream NN.
bool isVideoChunkOf(std::uint32_t id, unsigned stream) {
    const char tens = char('0' + stream / 10);
    const char ones = char('0' + stream % 10);
    return id == fourcc(tens, ones, 'd', 'c') || id == fourcc(tens, ones, 'd', 'b');
}

class ChunkWalker {
public:
    ChunkWalker(std::ifstream& f, std::uint64_t fileSize) : f_(f), fileSize_(fileSize) {}

    bool header(std::uint64_t pos, std::uint32_t& id, std::uint32_t& size) {
        std::array<std::uint8_t, 8> b{};
        if (!readAt(pos, b.data(), b.size())) return false;
        id = le32(b.data());
        size = le32(b.data() + 4);
        return true;
    }
    bool readAt(std::uint64_t pos, std::uint8_t* out, std::size_t n) {
        if (pos > fileSize_ || n > fileSize_ - pos) return false;
        f_.clear();
        f_.seekg(std::streamoff(pos));
        f_.read(reinterpret_cast<char*>(out), std::streamsize(n));
        return f_.gcount() == std::streamsize(n);
    }
    std::uint64_t fileSize() const { return fileSize_; }

private:
    std::ifstream& f_;
    std::uint64_t fileSize_;
};

}  // namespace

// ------------------------------------------------------------------------------------------------ Reader

bool Reader::open(const std::filesystem::path& path, std::string* error) {
    close();
    file_.open(path, std::ios::binary);
    if (!file_.is_open()) {
        setError(error, "cannot open file");
        return false;
    }
    file_.seekg(0, std::ios::end);
    const auto end = file_.tellg();
    if (end < 0) {
        close();
        setError(error, "cannot read file size");
        return false;
    }
    ChunkWalker walk(file_, std::uint64_t(end));

    std::array<std::uint8_t, 12> riff{};
    if (!walk.readAt(0, riff.data(), riff.size()) || le32(riff.data()) != kRIFF || le32(riff.data() + 8) != kAVI) {
        close();
        setError(error, "not a RIFF AVI file");
        return false;
    }

    bool haveVideo = false;
    unsigned videoStream = 0;

    // hdrl: find the first video stream's strh/strf.
    auto parseHdrl = [&](std::uint64_t pos, std::uint64_t listEnd) {
        unsigned stream = 0;
        while (pos + 8 <= listEnd) {
            std::uint32_t id = 0, size = 0;
            if (!walk.header(pos, id, size)) return;
            const std::uint64_t data = pos + 8;
            if (size > listEnd - data) return;
            if (id == kLIST && size >= 4) {
                std::uint8_t t[4];
                if (!walk.readAt(data, t, 4)) return;
                if (le32(t) == kStrl && !haveVideo) {
                    std::uint64_t p = data + 4;
                    const std::uint64_t strlEnd = data + size;
                    bool isVideo = false;
                    VideoFormat f;
                    bool haveStrf = false;
                    while (p + 8 <= strlEnd) {
                        std::uint32_t cid = 0, csize = 0;
                        if (!walk.header(p, cid, csize) || csize > strlEnd - (p + 8)) break;
                        if (cid == kStrh && csize >= 36) {
                            std::array<std::uint8_t, 36> h{};
                            if (!walk.readAt(p + 8, h.data(), h.size())) break;
                            isVideo = le32(h.data()) == kVids;
                            f.handler = le32(h.data() + 4);
                            f.scale = le32(h.data() + 20);
                            f.rate = le32(h.data() + 24);
                        } else if (cid == kStrf && csize >= 40) {
                            std::array<std::uint8_t, 40> b{};
                            if (!walk.readAt(p + 8, b.data(), b.size())) break;
                            f.width = le32(b.data() + 4) & 0x7FFFFFFFu;
                            f.bitmapHeight = std::int32_t(le32(b.data() + 8));
                            f.height = f.bitmapHeight < 0 ? std::uint32_t(0) - std::uint32_t(f.bitmapHeight)
                                                          : std::uint32_t(f.bitmapHeight);
                            f.bitCount = le16(b.data() + 14);
                            f.compression = le32(b.data() + 16);
                            f.frameBytes = le32(b.data() + 20);
                            haveStrf = true;
                        }
                        p += 8 + std::uint64_t(csize) + (csize & 1u);
                    }
                    if (isVideo && haveStrf) {
                        format_ = f;
                        haveVideo = true;
                        videoStream = stream;
                    }
                    stream++;
                } else if (le32(t) == kStrl) {
                    stream++;
                }
            }
            pos = data + size + (size & 1u);
        }
    };

    // movi (and "rec " lists inside it): collect the video chunks in file order.
    auto parseMovi = [&](auto& self, std::uint64_t pos, std::uint64_t listEnd, bool inRec) -> bool {
        while (pos + 8 <= listEnd) {
            std::uint32_t id = 0, size = 0;
            if (!walk.header(pos, id, size)) return false;
            const std::uint64_t data = pos + 8;
            if (size > listEnd - data) return false;  // truncated: keep the complete frames before it
            if (id == kLIST && size >= 4) {
                std::uint8_t t[4];
                if (!walk.readAt(data, t, 4)) return false;
                // "rec " lists sit directly in movi; nested ones are not AVI and are skipped (no unbounded recursion).
                if (le32(t) == kRec && !inRec && !self(self, data + 4, data + size, true)) return false;
            } else if (haveVideo && isVideoChunkOf(id, videoStream)) {
                frames_.push_back({data, size});
            }
            pos = data + size + (size & 1u);
        }
        return true;
    };

    // Top level: RIFF AVI, then any number of RIFF AVIX. A size that runs past the end of the file (a recording
    // that was never closed) is clamped to the file.
    std::uint64_t pos = 0;
    bool first = true;
    while (pos + 12 <= walk.fileSize()) {
        std::uint32_t id = 0, size = 0;
        if (!walk.header(pos, id, size)) break;
        std::uint8_t t[4];
        if (!walk.readAt(pos + 8, t, 4)) break;
        if (id != kRIFF || le32(t) != (first ? kAVI : kAVIX)) break;
        const std::uint64_t riffEnd = std::min<std::uint64_t>(pos + 8 + std::uint64_t(size), walk.fileSize());
        std::uint64_t p = pos + 12;
        bool truncated = false;
        while (p + 8 <= riffEnd) {
            std::uint32_t cid = 0, csize = 0;
            if (!walk.header(p, cid, csize)) break;
            const std::uint64_t data = p + 8;
            const std::uint64_t cend = std::min<std::uint64_t>(data + csize, riffEnd);
            if (cid == kLIST && csize >= 4) {
                std::uint8_t lt[4];
                if (!walk.readAt(data, lt, 4)) break;
                if (le32(lt) == kHdrl && first) parseHdrl(data + 4, cend);
                if (le32(lt) == kMovi && !parseMovi(parseMovi, data + 4, cend, false)) {
                    truncated = true;
                    break;
                }
            }
            if (data + csize > riffEnd) break;
            p = data + csize + (csize & 1u);
        }
        if (first && !haveVideo) {
            close();
            setError(error, "AVI file has no video stream");
            return false;
        }
        first = false;
        if (truncated) break;
        pos = pos + 8 + std::uint64_t(size) + (size & 1u);
    }
    if (first) {
        close();
        setError(error, "not a RIFF AVI file");
        return false;
    }
    return true;
}

void Reader::close() {
    if (file_.is_open()) file_.close();
    file_.clear();
    format_ = VideoFormat{};
    frames_.clear();
}

bool Reader::readFrame(std::uint64_t index, std::vector<std::uint8_t>& out) {
    if (!file_.is_open() || index >= frames_.size()) return false;
    const Entry& e = frames_[index];
    out.resize(e.size);
    if (e.size == 0) return true;
    file_.clear();
    file_.seekg(std::streamoff(e.offset));
    file_.read(reinterpret_cast<char*>(out.data()), std::streamsize(e.size));
    return file_.gcount() == std::streamsize(e.size);
}

// ------------------------------------------------------------------------------------------------ Writer

namespace {

void put16(std::vector<std::uint8_t>& b, std::uint16_t v) {
    b.push_back(std::uint8_t(v));
    b.push_back(std::uint8_t(v >> 8));
}
void put32(std::vector<std::uint8_t>& b, std::uint32_t v) {
    for (int i = 0; i < 4; i++) b.push_back(std::uint8_t(v >> (8 * i)));
}
void put64(std::vector<std::uint8_t>& b, std::uint64_t v) {
    for (int i = 0; i < 8; i++) b.push_back(std::uint8_t(v >> (8 * i)));
}

}  // namespace

std::uint64_t Writer::tell() {
    const auto p = file_.tellp();
    if (p < 0) {
        ok_ = false;
        return 0;
    }
    return std::uint64_t(p);
}

std::uint64_t Writer::beginChunk(std::uint32_t id) {
    const std::uint64_t start = tell();
    std::vector<std::uint8_t> b;
    put32(b, id);
    put32(b, 0);
    file_.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    return start;
}

std::uint64_t Writer::beginList(std::uint32_t listType, std::uint32_t formType) {
    const std::uint64_t start = beginChunk(listType);
    std::vector<std::uint8_t> b;
    put32(b, formType);
    file_.write(reinterpret_cast<const char*>(b.data()), 4);
    return start;
}

void Writer::endChunk(std::uint64_t start) {
    const std::uint64_t end = tell();
    const std::uint64_t size = end - start - 8;
    if (size & 1u) {
        const char pad = 0;
        file_.write(&pad, 1);
    }
    const std::uint64_t after = tell();
    std::vector<std::uint8_t> b;
    put32(b, std::uint32_t(size));
    file_.seekp(std::streamoff(start + 4));
    file_.write(reinterpret_cast<const char*>(b.data()), 4);
    file_.seekp(std::streamoff(after));
}

bool Writer::open(const std::filesystem::path& path, const VideoFormat& format, const Options& options, std::string* error) {
    close();
    if (format.width == 0 || format.height == 0 || format.frameBytes == 0 || format.rate == 0 || format.scale == 0) {
        setError(error, "invalid video format");
        return false;
    }
    file_.open(path, std::ios::binary | std::ios::in | std::ios::out | std::ios::trunc);
    if (!file_.is_open()) {
        setError(error, "cannot create file");
        return false;
    }
    format_ = format;
    options_ = options;
    ok_ = true;
    riffCount_ = 0;
    totalFrames_ = 0;
    largestFrame_ = 0;
    firstRiffFrames_ = 0;
    riffIndex_.clear();
    firstRiffIndex_.clear();
    superIndex_.clear();

    riffStart_ = beginList(kRIFF, kAVI);
    riffCount_ = 1;
    const std::uint64_t hdrl = beginList(kLIST, kHdrl);

    // avih, with the values FFmpeg writes.
    {
        std::vector<std::uint8_t> b;
        put32(b, kAvih);
        put32(b, 56);
        put32(b, std::uint32_t(std::uint64_t(1000000) * format.scale / format.rate));  // dwMicroSecPerFrame
        put32(b, std::uint32_t(std::uint64_t(format.frameBytes) * format.rate / format.scale));  // dwMaxBytesPerSec
        put32(b, 0);                    // dwPaddingGranularity
        put32(b, 0x10 | 0x100 | 0x800); // AVIF_HASINDEX | AVIF_ISINTERLEAVED | AVIF_TRUSTCKTYPE
        avihFramesPos_ = tell() + b.size();
        put32(b, 0);                    // dwTotalFrames (patched)
        put32(b, 0);                    // dwInitialFrames
        put32(b, 1);                    // dwStreams
        put32(b, 1024 * 1024);          // dwSuggestedBufferSize
        put32(b, format.width);
        put32(b, format.height);
        for (int i = 0; i < 4; i++) put32(b, 0);
        file_.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    }

    const std::uint64_t strl = beginList(kLIST, kStrl);
    {
        std::vector<std::uint8_t> b;
        put32(b, kStrh);
        put32(b, 56);
        put32(b, kVids);
        put32(b, format.handler);
        put32(b, 0);  // dwFlags
        put16(b, 0);  // wPriority
        put16(b, 0);  // wLanguage
        put32(b, 0);  // dwInitialFrames
        put32(b, format.scale);
        put32(b, format.rate);
        put32(b, 0);  // dwStart
        strhLengthPos_ = tell() + b.size();
        put32(b, 0);  // dwLength (patched)
        strhBufferPos_ = tell() + b.size();
        put32(b, format.frameBytes);  // dwSuggestedBufferSize
        put32(b, 0xFFFFFFFFu);        // dwQuality
        put32(b, 0);                  // dwSampleSize
        put16(b, 0);
        put16(b, 0);
        put16(b, std::uint16_t(format.width));
        put16(b, std::uint16_t(format.height));

        put32(b, kStrf);
        put32(b, 40);
        put32(b, 40);
        put32(b, format.width);
        put32(b, std::uint32_t(format.bitmapHeight != 0 ? format.bitmapHeight : std::int32_t(format.height)));
        put16(b, 1);
        put16(b, format.bitCount);
        put32(b, format.compression);
        strfSizePos_ = tell() + b.size();
        put32(b, format.frameBytes);
        for (int i = 0; i < 4; i++) put32(b, 0);
        file_.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    }
    // Room for the OpenDML super index, filled in only if the file grows past one RIFF (as FFmpeg does).
    superIndexPos_ = tell();
    {
        std::vector<std::uint8_t> b;
        put32(b, kJunk);
        put32(b, kSuperIndexBytes);
        b.resize(b.size() + kSuperIndexBytes, 0);
        file_.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    }
    endChunk(strl);
    // Room for LIST odml/dmlh.
    odmlPos_ = tell();
    {
        std::vector<std::uint8_t> b;
        put32(b, kJunk);
        put32(b, kOdmlBytes);
        b.resize(b.size() + kOdmlBytes, 0);
        file_.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    }
    endChunk(hdrl);

    if (!options.software.empty()) {
        const std::uint64_t info = beginList(kLIST, kInfo);
        const std::uint64_t isft = beginChunk(kIsft);
        file_.write(options.software.c_str(), std::streamsize(options.software.size() + 1));
        endChunk(isft);
        endChunk(info);
    }

    moviList_ = beginList(kLIST, kMovi);
    moviStart_ = moviList_ + 8;
    if (!file_.good()) ok_ = false;
    if (!ok_) {
        setError(error, "write error");
        file_.close();
        return false;
    }
    return true;
}

void Writer::writeStdIndex() {
    // AVISTDINDEX "ix00" for the frames of the current RIFF; offsets point at the chunk data, relative to the
    // movi LIST header (as FFmpeg's avi_write_ix).
    const std::uint64_t pos = tell();
    std::vector<std::uint8_t> b;
    put32(b, kStdIndex);
    put32(b, std::uint32_t(24 + riffIndex_.size() * 8));
    put16(b, 2);  // wLongsPerEntry
    b.push_back(0);  // bIndexSubType
    b.push_back(1);  // bIndexType = AVI_INDEX_OF_CHUNKS
    put32(b, std::uint32_t(riffIndex_.size()));
    put32(b, kVideoChunk);
    put64(b, moviList_);
    put32(b, 0);
    for (const IndexEntry& e : riffIndex_) {
        put32(b, std::uint32_t(e.chunkPos - moviList_ + 8));
        put32(b, e.size & 0x7FFFFFFFu);  // every frame is a key frame
    }
    file_.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    superIndex_.push_back({pos, std::uint32_t(b.size()), std::uint32_t(riffIndex_.size())});
}

void Writer::writeIdx1() {
    // AVI 1.0 index of the first RIFF; offsets relative to the "movi" form type.
    std::vector<std::uint8_t> b;
    put32(b, kIdx1);
    put32(b, std::uint32_t(firstRiffIndex_.size() * 16));
    for (const IndexEntry& e : firstRiffIndex_) {
        put32(b, kVideoChunk);
        put32(b, 0x10);  // AVIIF_KEYFRAME
        put32(b, std::uint32_t(e.chunkPos - moviStart_));
        put32(b, e.size);
    }
    file_.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
}

void Writer::closeRiff(bool openDml) {
    // FFmpeg's avi_start_new_riff / avi_write_trailer: the standard index (OpenDML files only), end movi, the
    // AVI 1.0 index (first RIFF only), end RIFF.
    if (openDml) writeStdIndex();
    endChunk(moviList_);
    if (riffCount_ == 1) {
        firstRiffIndex_ = riffIndex_;
        firstRiffFrames_ = riffIndex_.size();
        writeIdx1();
    }
    endChunk(riffStart_);
}

bool Writer::writeFrame(std::span<const std::uint8_t> frame) {
    if (!file_.is_open() || !ok_) return false;
    // Uncompressed: every frame is exactly frameBytes. Compressed (MJPG): any size; frameBytes is the largest expected
    // and the headers get the largest written at close.
    if (format_.compression == 0 ? frame.size() != format_.frameBytes : frame.empty()) return false;
    largestFrame_ = std::max<std::uint64_t>(largestFrame_, frame.size());
    if (superIndex_.size() >= kMasterIndexEntries) return false;  // 256 RIFFs: the super index is full
    if (tell() - riffStart_ > options_.riffLimit) {
        closeRiff(true);  // a second RIFF follows, so this is an OpenDML file
        riffIndex_.clear();
        riffCount_++;
        riffStart_ = beginList(kRIFF, kAVIX);
        moviList_ = beginList(kLIST, kMovi);
        moviStart_ = moviList_ + 8;
    }
    const std::uint64_t pos = beginChunk(kVideoChunk);
    file_.write(reinterpret_cast<const char*>(frame.data()), std::streamsize(frame.size()));
    endChunk(pos);
    riffIndex_.push_back({pos, std::uint32_t(frame.size())});
    totalFrames_++;
    if (!file_.good()) ok_ = false;
    return ok_;
}

bool Writer::close() {
    if (!file_.is_open()) return ok_;
    closeRiff(riffCount_ > 1);

    auto patch32 = [&](std::uint64_t pos, std::uint32_t v) {
        std::vector<std::uint8_t> b;
        put32(b, v);
        file_.seekp(std::streamoff(pos));
        file_.write(reinterpret_cast<const char*>(b.data()), 4);
    };
    // As FFmpeg: avih counts the first RIFF's frames, strh and dmlh all of them.
    patch32(avihFramesPos_, std::uint32_t(firstRiffFrames_));
    patch32(strhLengthPos_, std::uint32_t(totalFrames_));
    if (format_.compression != 0 && largestFrame_ > 0) {  // compressed: the real largest frame
        patch32(strhBufferPos_, std::uint32_t(largestFrame_));
        patch32(strfSizePos_, std::uint32_t(largestFrame_));
    }
    if (riffCount_ > 1) {
        std::vector<std::uint8_t> b;
        put32(b, kIndx);
        put32(b, kSuperIndexBytes);
        put16(b, 4);  // wLongsPerEntry
        b.push_back(0);
        b.push_back(0);  // AVI_INDEX_OF_INDEXES
        put32(b, std::uint32_t(superIndex_.size()));
        put32(b, kVideoChunk);
        put32(b, 0);
        put32(b, 0);
        put32(b, 0);
        for (const SuperEntry& e : superIndex_) {
            put64(b, e.offset);
            put32(b, e.size);
            put32(b, e.frames);
        }
        b.resize(8 + kSuperIndexBytes, 0);
        file_.seekp(std::streamoff(superIndexPos_));
        file_.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));

        std::vector<std::uint8_t> o;
        put32(o, kLIST);
        put32(o, kOdmlBytes);
        put32(o, kOdml);
        put32(o, kDmlh);
        put32(o, 248);
        put32(o, std::uint32_t(totalFrames_));
        o.resize(8 + kOdmlBytes, 0);
        file_.seekp(std::streamoff(odmlPos_));
        file_.write(reinterpret_cast<const char*>(o.data()), std::streamsize(o.size()));
    }
    file_.flush();
    if (!file_.good()) ok_ = false;
    file_.close();
    return ok_;
}

}  // namespace ircam::avi
