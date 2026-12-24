// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavdevice/avdevice.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/time.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

#include <string>
#include <utility>
#include <vector>

namespace tvforge {

inline std::string averr(int e)
{
    char buf[AV_ERROR_MAX_STRING_SIZE] = { 0 };
    av_strerror(e, buf, sizeof(buf));
    return buf;
}

struct AVFrameDeleter {
    void operator()(AVFrame* f) const { av_frame_free(&f); }
};
struct AVPacketDeleter {
    void operator()(AVPacket* p) const { av_packet_free(&p); }
};

#if defined(_WIN32)
// DirectShow capture devices of one media type: { name to open, description }
inline std::vector<std::pair<std::string, std::string>> dshowDevices(AVMediaType type)
{
    std::vector<std::pair<std::string, std::string>> out;
    const AVInputFormat* dshow = av_find_input_format("dshow");
    AVDeviceInfoList* list = nullptr;
    if (!dshow || avdevice_list_input_sources(dshow, nullptr, nullptr, &list) < 0 || !list)
        return out;
    for (int i = 0; i < list->nb_devices; i++) {
        const AVDeviceInfo* d = list->devices[i];
        bool match = d->nb_media_types == 0;
        for (int k = 0; k < d->nb_media_types; k++)
            match = match || d->media_types[k] == type;
        const char* name = d->device_name ? d->device_name : d->device_description;
        if (match && name)
            out.emplace_back(name, d->device_description ? d->device_description : name);
    }
    avdevice_free_list_devices(&list);
    return out;
}
#endif

} // namespace tvforge
