// SPDX-License-Identifier: GPL-3.0-or-later
#include "HackRfSink.h"
#include "../core/TsFifo.h"

#include <libhackrf/hackrf.h>

#if defined(__ANDROID__)
#include "../platform/AndroidPlatform.h"
#endif

#include <cstring>
#include <mutex>

namespace tvforge {

namespace {
std::mutex g_initMutex;
int g_initCount = 0;

bool hackrfInit(std::string* error)
{
    std::lock_guard<std::mutex> lk(g_initMutex);
    if (g_initCount == 0) {
        const int r = hackrf_init();
        if (r != HACKRF_SUCCESS) {
            if (error)
                *error = std::string("hackrf_init failed: ") +
                         hackrf_error_name(static_cast<hackrf_error>(r));
            return false;
        }
    }
    g_initCount++;
    return true;
}

void hackrfExit()
{
    std::lock_guard<std::mutex> lk(g_initMutex);
    if (g_initCount > 0 && --g_initCount == 0)
        hackrf_exit();
}

std::string err(const char* what, int r)
{
    return std::string(what) + ": " + hackrf_error_name(static_cast<hackrf_error>(r));
}
} // namespace

HackRfSink::HackRfSink() = default;

HackRfSink::~HackRfSink() { close(); }

std::vector<HackRfDeviceInfo> HackRfSink::listDevices(std::string* error)
{
    std::vector<HackRfDeviceInfo> out;
#if defined(__ANDROID__)
    // libusb cannot enumerate USB devices on Android: ask the USB manager.
    // The serial number is only readable once the user allowed access.
    (void)error;
    for (const auto& a : android::listHackRfs()) {
        HackRfDeviceInfo d;
        d.board = a.product;
        out.push_back(d);
    }
    return out;
#endif
    if (!hackrfInit(error))
        return out;
    hackrf_device_list_t* list = hackrf_device_list();
    if (list) {
        for (int i = 0; i < list->devicecount; i++) {
            HackRfDeviceInfo d;
            d.serial = list->serial_numbers[i] ? list->serial_numbers[i] : "";
            switch (list->usb_board_ids[i]) {
            case USB_BOARD_ID_HACKRF_ONE:
                d.board = "HackRF One";
                break;
            case USB_BOARD_ID_JAWBREAKER:
                d.board = "Jawbreaker";
                break;
            case USB_BOARD_ID_RAD1O:
                d.board = "rad1o";
                break;
            default:
                d.board = "HackRF";
                break;
            }
            out.push_back(d);
        }
        hackrf_device_list_free(list);
    }
    hackrfExit();
    return out;
}

bool HackRfSink::open(const std::string& serial, std::string& error)
{
    close();
    if (!hackrfInit(&error))
        return false;
#if defined(__ANDROID__)
    (void)serial;
    const int fd = android::openHackRf();
    if (fd < 0) {
        error = fd == -2 ? "Allow TVForge to use the HackRF in the Android dialog, then start again"
                         : "No HackRF found: plug it in with a USB OTG adapter";
        hackrfExit();
        return false;
    }
    int r = hackrf_open_by_fd(fd, &m_dev);
    if (r != HACKRF_SUCCESS)
        android::closeHackRf();
#else
    int r = serial.empty() ? hackrf_open(&m_dev) : hackrf_open_by_serial(serial.c_str(), &m_dev);
#endif
    if (r != HACKRF_SUCCESS) {
        error = err("Cannot open HackRF", r);
        m_dev = nullptr;
        hackrfExit();
        return false;
    }
    return true;
}

void HackRfSink::close()
{
    stopTx();
    if (m_dev) {
        hackrf_set_amp_enable(m_dev, 0);
        hackrf_set_txvga_gain(m_dev, 0);
        hackrf_close(m_dev);
        m_dev = nullptr;
#if defined(__ANDROID__)
        android::closeHackRf();
#endif
        hackrfExit();
    }
}

bool HackRfSink::configure(uint64_t frequencyHz, double sampleRate, double basebandFilterHz,
                           int txVgaGainDb, bool ampEnabled, std::string& error)
{
    if (!m_dev) {
        error = "HackRF not open";
        return false;
    }
    int r = hackrf_set_sample_rate(m_dev, sampleRate);
    if (r != HACKRF_SUCCESS) {
        error = err("hackrf_set_sample_rate", r);
        return false;
    }
    const uint32_t bw = hackrf_compute_baseband_filter_bw(uint32_t(basebandFilterHz));
    r = hackrf_set_baseband_filter_bandwidth(m_dev, bw);
    if (r != HACKRF_SUCCESS) {
        error = err("hackrf_set_baseband_filter_bandwidth", r);
        return false;
    }
    r = hackrf_set_freq(m_dev, frequencyHz);
    if (r != HACKRF_SUCCESS) {
        error = err("hackrf_set_freq", r);
        return false;
    }
    hackrf_set_antenna_enable(m_dev, 0); // never power the antenna port
    r = hackrf_set_amp_enable(m_dev, ampEnabled ? 1 : 0);
    if (r != HACKRF_SUCCESS) {
        error = err("hackrf_set_amp_enable", r);
        return false;
    }
    r = hackrf_set_txvga_gain(m_dev, uint32_t(txVgaGainDb));
    if (r != HACKRF_SUCCESS) {
        error = err("hackrf_set_txvga_gain", r);
        return false;
    }
    return true;
}

bool HackRfSink::setTxGain(int db)
{
    return m_dev && hackrf_set_txvga_gain(m_dev, uint32_t(db)) == HACKRF_SUCCESS;
}

bool HackRfSink::setAmp(bool on)
{
    return m_dev && hackrf_set_amp_enable(m_dev, on ? 1 : 0) == HACKRF_SUCCESS;
}

bool HackRfSink::setFrequency(uint64_t hz)
{
    return m_dev && hackrf_set_freq(m_dev, hz) == HACKRF_SUCCESS;
}

struct HackRfCallbacks {
    static int tx(hackrf_transfer* t);
};

int HackRfCallbacks::tx(hackrf_transfer* t)
{
    auto* self = static_cast<HackRfSink*>(t->tx_ctx);
    int8_t* buf = reinterpret_cast<int8_t*>(t->buffer);
    // Always fill the whole USB buffer (older libhackrf versions ignore
    // valid_length for TX, newer ones send valid_length bytes).
    const size_t want = size_t(t->buffer_length);
    t->valid_length = t->buffer_length;
    size_t got = self->m_ring ? self->m_ring->read(buf, want) : 0;
    if (got < want) {
        std::memset(buf + got, 0, want - got);
        self->m_underruns++;
    }
    self->m_bytes += want;
    return 0;
}

bool HackRfSink::startTx(IqRing* ring, std::string& error)
{
    if (!m_dev) {
        error = "HackRF not open";
        return false;
    }
    m_ring = ring;
    m_underruns = 0;
    m_bytes = 0;
    const int r = hackrf_start_tx(m_dev, &HackRfCallbacks::tx, this);
    if (r != HACKRF_SUCCESS) {
        error = err("hackrf_start_tx", r);
        return false;
    }
    m_tx = true;
    return true;
}

void HackRfSink::stopTx()
{
    if (m_dev && m_tx) {
        hackrf_stop_tx(m_dev);
        m_tx = false;
    }
    m_ring = nullptr;
}

bool HackRfSink::streaming() const
{
    return m_dev && m_tx && hackrf_is_streaming(m_dev) == HACKRF_TRUE;
}

} // namespace tvforge
