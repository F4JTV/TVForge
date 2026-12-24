// SPDX-License-Identifier: GPL-3.0-or-later
#include "TeletextPages.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace tvforge {

namespace {

// Level 1 spacing attributes (ETS 300 706, 12.2)
enum : char {
    AlphaRed = 0x01, AlphaGreen = 0x02, AlphaYellow = 0x03, AlphaBlue = 0x04,
    AlphaMagenta = 0x05, AlphaCyan = 0x06, AlphaWhite = 0x07, Flash = 0x08, Steady = 0x09,
    EndBox = 0x0A, StartBox = 0x0B, NormalHeight = 0x0C, DoubleHeight = 0x0D,
    MosaicRed = 0x11, MosaicGreen = 0x12, MosaicYellow = 0x13, MosaicBlue = 0x14,
    MosaicMagenta = 0x15, MosaicCyan = 0x16, MosaicWhite = 0x17,
    BlackBackground = 0x1C, NewBackground = 0x1D,
};

// One display row of at most 40 characters, control codes included.
class Row
{
public:
    Row& code(char c)
    {
        m_s.push_back(c);
        return *this;
    }
    Row& text(const std::string& t)
    {
        for (char c : t)
            m_s.push_back((c >= 0x20 && c < 0x7F) ? c : ' ');
        return *this;
    }
    Row& repeat(char c, int n)
    {
        m_s.append(size_t(std::max(0, n)), c);
        return *this;
    }
    // TTI line: control codes as ESC + (code + 0x40), padded to 40
    std::string tti() const
    {
        std::string s = m_s.substr(0, 40);
        s.resize(40, ' ');
        std::string o;
        for (char c : s) {
            if (static_cast<unsigned char>(c) < 0x20) {
                o.push_back(0x1B);
                o.push_back(char(c + 0x40));
            } else {
                o.push_back(c);
            }
        }
        return o;
    }

private:
    std::string m_s;
};

class Page
{
public:
    Page(int number, const std::string& description, int status = 0x8000)
        : m_number(number), m_desc(description), m_status(status)
    {
    }
    void set(int row, const Row& r) { m_rows.emplace_back(row, r); }
    void links(int red, int green, int yellow, int cyan)
    {
        char b[64];
        std::snprintf(b, sizeof(b), "FL,%x,%x,%x,%x,8ff,100", red, green, yellow, cyan);
        m_links = b;
    }
    bool write(const std::string& dir) const
    {
        char name[32];
        std::snprintf(name, sizeof(name), "/P%03X.tti", m_number);
        std::ofstream f(dir + name, std::ios::binary);
        if (!f)
            return false;
        char b[32];
        std::snprintf(b, sizeof(b), "PN,%X00\r\n", m_number);
        f << "DE," << m_desc << "\r\n" << b;
        std::snprintf(b, sizeof(b), "SC,0000\r\nPS,%04X\r\n", m_status);
        f << b;
        for (const auto& [row, r] : m_rows)
            f << "OL," << row << "," << r.tti() << "\r\n";
        if (!m_links.empty())
            f << m_links << "\r\n";
        return bool(f);
    }

private:
    int m_number;
    std::string m_desc;
    int m_status;
    std::vector<std::pair<int, Row>> m_rows;
    std::string m_links;
};

Row titleRow(const std::string& title)
{
    return Row().code(AlphaBlue).code(NewBackground).code(AlphaYellow).code(DoubleHeight).text(title);
}

Row fastextRow()
{
    return Row()
        .code(AlphaRed).text("Colours ")
        .code(AlphaGreen).text("Info    ")
        .code(AlphaYellow).text("Subtitles ")
        .code(AlphaCyan).text("Index");
}

std::string freqText(double hz)
{
    char b[32];
    std::snprintf(b, sizeof(b), "%.2f MHz", hz / 1e6);
    return b;
}

} // namespace

bool writeTeletextPages(const std::string& dir, const AnalogConfig& cfg, const std::string& version)
{
    const bool secam = cfg.system == AnalogSystem::SecamL;
    const bool fm = cfg.system == AnalogSystem::PalFm;
    const std::string system = fm ? "FM-ATV PAL" : secam ? (cfg.inverted ? "SECAM L'" : "SECAM L") : "PAL B/G";
    const std::string sound = secam ? "AM 6.5 MHz" : "FM 5.5 MHz";
    const double vision = cfg.visionFrequencyHz;
    const double soundHz = vision + (cfg.inverted ? -1 : 1) * analogSoundCarrier(cfg.system);
    const bool nicam = cfg.nicam && !fm;
    bool ok = true;

    // ---- 100: index
    {
        Page p(0x100, "TVForge index");
        p.set(1, titleRow(" " + cfg.serviceName));
        p.set(4, Row().code(AlphaWhite).text(" Analogue test transmission"));
        p.set(5, Row().code(AlphaCyan).text(" " + system + (nicam ? ", NICAM stereo" : ", mono")));
        if (vision > 0)
            p.set(6, Row().code(AlphaCyan).text(" " + (cfg.channelName.empty() ? std::string() : cfg.channelName + "  ") +
                                                 (fm ? "carrier " : "vision ") + freqText(vision)));
        p.set(9, Row().code(AlphaYellow).text(" 101").code(AlphaWhite).text("Colours and graphics"));
        p.set(11, Row().code(AlphaYellow).text(" 102").code(AlphaWhite).text("Technical information"));
        p.set(13, Row().code(AlphaYellow).text(" 888").code(AlphaWhite).text("Subtitles test"));
        p.set(17, Row().code(AlphaGreen).text(" The clock in the header row is the"));
        p.set(18, Row().code(AlphaGreen).text(" transmitter's local time."));
        p.set(21, Row().code(AlphaMagenta).text(" Generated by TVForge " + version));
        p.set(24, fastextRow());
        p.links(0x101, 0x102, 0x888, 0x100);
        ok &= p.write(dir);
    }

    // ---- 101: colours and graphics
    {
        Page p(0x101, "TVForge colours");
        p.set(1, titleRow(" Colours and graphics"));
        const char mosaic[] = { MosaicWhite, MosaicYellow, MosaicCyan, MosaicGreen,
                                MosaicMagenta, MosaicRed, MosaicBlue };
        for (int r = 4; r <= 9; r++) {
            Row row;
            for (char m : mosaic)
                row.code(m).repeat(0x7F, 4); // full sixel blocks
            p.set(r, row);
        }
        p.set(11, Row().code(AlphaWhite).text("White ").code(AlphaYellow).text("Yellow ")
                      .code(AlphaCyan).text("Cyan ").code(AlphaGreen).text("Green"));
        p.set(12, Row().code(AlphaMagenta).text("Magenta ").code(AlphaRed).text("Red ")
                      .code(AlphaBlue).text("Blue"));
        p.set(14, Row().code(AlphaYellow).code(DoubleHeight).text("Double height"));
        p.set(17, Row().code(AlphaWhite).code(Flash).text("Flashing text").code(Steady).text(" steady"));
        p.set(19, Row().code(AlphaRed).code(NewBackground).code(AlphaWhite).text(" White on red ")
                      .code(BlackBackground));
        p.set(20, Row().code(AlphaCyan).code(NewBackground).code(AlphaBlue).text(" Blue on cyan ")
                      .code(BlackBackground));
        {
            Row g;
            g.code(MosaicGreen);
            for (int c = 0x21; c < 0x40; c++)
                g.code(char(c)); // the 31 first sixel patterns
            p.set(22, g);
        }
        p.set(24, fastextRow());
        p.links(0x101, 0x102, 0x888, 0x100);
        ok &= p.write(dir);
    }

    // ---- 102: technical information
    {
        Page p(0x102, "TVForge information");
        p.set(1, titleRow(" Technical information"));
        int r = 4;
        auto line = [&](const std::string& k, const std::string& v) {
            p.set(r, Row().code(AlphaCyan).text(k).code(AlphaWhite).text(v));
            r += 1;
        };
        line(" System    ", system + (cfg.colour ? "" : " (mono)"));
        if (!cfg.channelName.empty())
            line(" Channel   ", cfg.channelName);
        if (fm) {
            char dev[64];
            std::snprintf(dev, sizeof(dev), "FM %.0f MHz/V CCIR 405", cfg.fmDeviationHz / 1e6);
            if (vision > 0)
                line(" Carrier   ", freqText(vision));
            line(" Video     ", dev);
            line(" Sound     ", "subcarrier " + freqText(cfg.fmSubcarrierHz) + " FM");
        } else if (vision > 0) {
            line(" Vision    ", freqText(vision));
            line(" Sound     ", freqText(soundHz) + " " + (secam ? "AM" : "FM"));
            if (nicam)
                line(" NICAM     ", freqText(vision + (cfg.inverted ? -1 : 1) * analogNicamCarrier(cfg.system)));
        } else {
            line(" Sound     ", sound);
        }
        line(" Stereo    ", nicam ? "NICAM 728" : "none (mono)");
        line(" Picture   ", cfg.widescreen ? "16:9 anamorphic" : "4:3");
        line(" WSS       ", cfg.wss ? (cfg.widescreen ? "16:9 full format" : "4:3 full format") : "off");
        line(" Teletext  ", "level 1, pages 100-102, 888");
        r += 1;
        line(" Software  ", "TVForge " + version);
        line(" Signal    ", "hacktv generator");
        p.set(24, fastextRow());
        p.links(0x101, 0x102, 0x888, 0x100);
        ok &= p.write(dir);
    }

    // ---- 888: subtitles (boxed text, subtitle + suppress header flags)
    {
        Page p(0x888, "TVForge subtitles", 0x8000 | 0x0002 | 0x0004);
        p.set(20, Row().code(AlphaWhite).code(StartBox).code(StartBox).text(cfg.serviceName + " subtitles test")
                      .code(EndBox).code(EndBox));
        p.set(22, Row().code(AlphaYellow).code(StartBox).code(StartBox).text("Line two of the subtitle")
                      .code(EndBox).code(EndBox));
        ok &= p.write(dir);
    }
    return ok;
}

} // namespace tvforge
