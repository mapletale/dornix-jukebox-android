#include "meter.h"

#include "../library/paths.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

namespace {

constexpr double kStep = 0.04;   // one peak for so many seconds
constexpr double kAhead = 6;     // measured in advance
constexpr double kReach = 30;    // further than this it is quicker to seek than to read on

struct FormatCloser { void operator()(AVFormatContext *f) const { avformat_close_input(&f); } };
struct CodecCloser { void operator()(AVCodecContext *c) const { avcodec_free_context(&c); } };
struct PacketFree { void operator()(AVPacket *p) const { av_packet_free(&p); } };
struct FrameFree { void operator()(AVFrame *f) const { av_frame_free(&f); } };

template<typename T> double loudest(const uint8_t *data, int count, double scale, double zero = 0)
{
    const auto *v = reinterpret_cast<const T *>(data);
    double top = 0;
    for (int i = 0; i < count; ++i)
        top = std::max(top, std::abs(double(v[i]) - zero));
    return top * scale;
}

double loudest(AVSampleFormat format, const uint8_t *data, int count)
{
    switch (av_get_packed_sample_fmt(format)) {
    case AV_SAMPLE_FMT_U8: return loudest<uint8_t>(data, count, 1.0 / 128, 128);
    case AV_SAMPLE_FMT_S16: return loudest<int16_t>(data, count, 1.0 / 32768);
    case AV_SAMPLE_FMT_S32: return loudest<int32_t>(data, count, 1.0 / 2147483648.0);
    case AV_SAMPLE_FMT_S64: return loudest<int64_t>(data, count, 1.0 / 9223372036854775808.0);
    case AV_SAMPLE_FMT_FLT: return loudest<float>(data, count, 1);
    case AV_SAMPLE_FMT_DBL: return loudest<double>(data, count, 1);
    default: return 0;
    }
}

} // namespace

struct Meter::Private {
    std::mutex mutex;
    std::condition_variable wake;
    std::atomic<bool> quit{false};
    // What is wanted
    QString path;
    double second = 0;
    std::atomic<int> job{0}; // another file or another place
    // What is known: peaks[i] belongs to the moment (first + i) * kStep
    std::vector<float> peaks;
    int64_t first = 0;

    double end() const { return double(first + int64_t(peaks.size())) * kStep; }

    void write(double from, double length, float peak)
    {
        const int64_t a = std::max(first, int64_t(from / kStep)), b = std::max(a, int64_t((from + length) / kStep));
        if (b < first || b - first > 1'000'000)
            return;
        if (size_t(b - first) >= peaks.size())
            peaks.resize(size_t(b - first) + 1, 0);
        for (int64_t i = a; i <= b; ++i)
            peaks[size_t(i - first)] = std::max(peaks[size_t(i - first)], peak);
    }

    void work()
    {
        int done = 0;
        for (;;) {
            QString file;
            double from = 0;
            int mine = 0;
            {
                std::unique_lock lock(mutex);
                wake.wait(lock, [&] { return quit || job != done; });
                if (quit)
                    return;
                mine = done = job;
                file = path;
                from = second;
            }
            measure(file, from, mine);
        }
    }

    void measure(const QString &file, double from, int mine)
    {
        const auto stale = [&] { return quit || job != mine; };
        AVFormatContext *raw = nullptr;
        if (avformat_open_input(&raw, ("file:" + nativePath(file)).constData(), nullptr, nullptr) < 0)
            return;
        const std::unique_ptr<AVFormatContext, FormatCloser> format(raw);
        const AVCodec *codec = nullptr;
        if (stale() || avformat_find_stream_info(raw, nullptr) < 0)
            return;
        const int stream = av_find_best_stream(raw, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0);
        if (stream < 0 || !codec)
            return;
        for (unsigned i = 0; i < raw->nb_streams; ++i)
            if (int(i) != stream)
                raw->streams[i]->discard = AVDISCARD_ALL;
        const AVStream *st = raw->streams[stream];
        const std::unique_ptr<AVCodecContext, CodecCloser> dec(avcodec_alloc_context3(codec));
        if (!dec || avcodec_parameters_to_context(dec.get(), st->codecpar) < 0)
            return;
        dec->pkt_timebase = st->time_base;
        if (avcodec_open2(dec.get(), codec, nullptr) < 0)
            return;
        // The player counts from the beginning of the file, whatever the file itself says.
        const double zero = raw->start_time != AV_NOPTS_VALUE ? double(raw->start_time) / AV_TIME_BASE : 0;
        if (from > 1)
            avformat_seek_file(raw, -1, INT64_MIN, int64_t((from + zero) * AV_TIME_BASE), int64_t((from + zero) * AV_TIME_BASE), 0);
        const std::unique_ptr<AVPacket, PacketFree> packet(av_packet_alloc());
        const std::unique_ptr<AVFrame, FrameFree> frame(av_frame_alloc());
        double clock = from > 1 ? from : 0; // for the rare frames without a time of their own
        for (int bad = 0; !stale();) {
            const int r = av_read_frame(raw, packet.get());
            if (r == AVERROR(EAGAIN))
                continue;
            if (r < 0)
                return;
            const bool wrong = packet->stream_index == stream && avcodec_send_packet(dec.get(), packet.get()) < 0;
            av_packet_unref(packet.get());
            if (wrong && ++bad > 200)
                return;
            while (avcodec_receive_frame(dec.get(), frame.get()) >= 0) {
                if (frame->sample_rate <= 0 || frame->nb_samples <= 0)
                    continue;
                if (frame->best_effort_timestamp != AV_NOPTS_VALUE)
                    clock = double(frame->best_effort_timestamp) * av_q2d(st->time_base) - zero;
                const auto kind = AVSampleFormat(frame->format);
                const int channels = frame->ch_layout.nb_channels, size = av_get_bytes_per_sample(kind);
                const bool planar = av_sample_fmt_is_planar(kind);
                const int most = std::max(1, int(frame->sample_rate * kStep));
                const std::lock_guard lock(mutex);
                for (int at = 0; at < frame->nb_samples; at += most) {
                    const int n = std::min(most, frame->nb_samples - at);
                    double peak = 0;
                    if (planar)
                        for (int c = 0; c < channels; ++c)
                            peak = std::max(peak, loudest(kind, frame->extended_data[c] + size_t(at) * size_t(size), n));
                    else
                        peak = loudest(kind, frame->extended_data[0] + size_t(at) * size_t(size) * size_t(channels), n * channels);
                    if (job == mine && clock >= 0)
                        write(clock + double(at) / frame->sample_rate, double(n) / frame->sample_rate * 0.99, float(std::min(peak, 1.0)));
                }
                clock += double(frame->nb_samples) / frame->sample_rate;
            }
            std::unique_lock lock(mutex);
            wake.wait(lock, [&] { return stale() || end() < second + kAhead; });
        }
    }
};

Meter::Meter() : d(std::make_shared<Private>())
{
    std::thread([d = d] { d->work(); }).detach();
}

Meter::~Meter()
{
    {
        const std::lock_guard lock(d->mutex);
        d->quit = true;
    }
    d->wake.notify_all();
}

double Meter::at(const QString &path, double second)
{
    double loud = 0;
    {
        const std::lock_guard lock(d->mutex);
        const int64_t i = int64_t(std::max(0.0, second) / kStep) - d->first;
        d->second = second;
        if (path != d->path || i < 0 || second > d->end() + kReach) {
            d->path = path;
            d->peaks.clear();
            d->first = std::max<int64_t>(0, int64_t(second / kStep));
            ++d->job;
        } else if (size_t(i) < d->peaks.size()) {
            loud = d->peaks[size_t(i)];
        }
    }
    d->wake.notify_all();
    return loud;
}
