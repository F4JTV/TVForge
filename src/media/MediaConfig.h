// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "SiTables.h"

#include <string>

namespace tvforge {

enum class SourceType { Webcam = 0, File = 1, TsFile = 2, TestPattern = 3, Network = 4 };
enum class VideoCodec { Mpeg2 = 0, H264 = 1, Hevc = 2 };
enum class AudioCodec { Mp2 = 0, Aac = 1, Ac3 = 2, Eac3 = 3 };

struct MediaConfig {
    SourceType source = SourceType::TestPattern;

    // Webcam / microphone
    std::string videoDevice = "/dev/video0";
    std::string videoInputFormat; // "", "mjpeg", "yuyv422", ...
    int captureWidth = 1280;
    int captureHeight = 720;
    int captureFps = 30;
    std::string audioDevice = "default"; // PulseAudio source, "" = no audio

    // Files
    std::string filePath;
    bool loop = true;
    std::string tsPath;

    // Network
    std::string url = "udp://@:1234";

    // Test pattern
    std::string patternTitle = "TVForge";
    bool continuousTone = false;

    // Encoding
    VideoCodec videoCodec = VideoCodec::H264;
    int width = 1280;
    int height = 720;
    int fpsNum = 25;
    int fpsDen = 1;
    bool sdWide = true;        // 16:9 anamorphic for 720x576
    int videoBitrate = 0;      // bit/s, 0 = automatic
    std::string preset = "veryfast";
    int gopFrames = 0;         // 0 = one second
    AudioCodec audioCodec = AudioCodec::Mp2;
    int audioBitrate = 192000;
    std::string audioLanguage = "fra";

    // Multiplex
    double muxrate = 0.0; // = useful bitrate of the channel
    ServiceInfo service;

    // Analogue modes: raw pictures (width x height above) and 32 kHz sound
    // instead of a TS. sarNum/sarDen: pixel aspect ratio of the raster
    // (0 = automatic), aspect: display aspect ratio signalled with the picture.
    int sarNum = 0;
    int sarDen = 0;
    float aspect = 4.0f / 3.0f;
};

// Video bitrate actually usable for a given multiplex rate and audio rate.
int maxVideoBitrate(double muxrate, int audioBitrate);

// Below this, the video encoders cannot produce a usable picture.
constexpr int kMinVideoBitrate = 64000;
int recommendedVideoBitrate(VideoCodec codec, int width, int height);

} // namespace tvforge
