#include "util/datetime_util.h"

#include <cmath>
#include <iomanip>
#include <sstream>

namespace industrial_agent {

static Int64 days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    const Int64 era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<Int64>(doe) - 719468;
}

static Optional<Int64> parse_civil_ms(int y, int mo, int d, int h, int mi, int s, int ms) {
    const Int64 days = days_from_civil(y, mo, d);
    const Int64 sec = days * 86400LL + h * 3600LL + mi * 60LL + s;
    // Stored timestamps are UTC+8; convert to UTC epoch ms
    return sec * 1000LL + ms - 8LL * 3600LL * 1000LL;
}

Optional<Int64> parse_timestamp_ms(const String& text) {
    if (text.size() >= 23 && text[4] == '-' && text[10] == ' ') {
        try {
            int y = std::stoi(text.substr(0, 4));
            int mo = std::stoi(text.substr(5, 2));
            int d = std::stoi(text.substr(8, 2));
            int h = std::stoi(text.substr(11, 2));
            int mi = std::stoi(text.substr(14, 2));
            int s = std::stoi(text.substr(17, 2));
            int ms = std::stoi(text.substr(20, 3));
            return parse_civil_ms(y, mo, d, h, mi, s, ms);
        } catch (...) {
            return std::nullopt;
        }
    }
    String t = text;
    int tz_hours = 8;
    size_t plus = t.rfind('+');
    size_t minus = t.rfind('-');
    size_t tz_pos = String::npos;
    if (plus > 10) tz_pos = plus;
    else if (minus > 10) tz_pos = minus;
    if (tz_pos != String::npos) {
        try {
            tz_hours = std::stoi(t.substr(tz_pos + 1, 2));
            t = t.substr(0, tz_pos);
        } catch (...) {
        }
    }
    for (char& c : t) {
        if (c == 'T') c = ' ';
    }
    if (t.size() >= 19) {
        try {
            int y = std::stoi(t.substr(0, 4));
            int mo = std::stoi(t.substr(5, 2));
            int d = std::stoi(t.substr(8, 2));
            int h = std::stoi(t.substr(11, 2));
            int mi = std::stoi(t.substr(14, 2));
            int s = std::stoi(t.substr(17, 2));
            int ms = 0;
            if (t.size() > 20 && t[19] == '.') {
                String frac = t.substr(20);
                while (frac.size() < 3) frac += '0';
                ms = std::stoi(frac.substr(0, 3));
            }
            const Int64 days = days_from_civil(y, mo, d);
            const Int64 sec = days * 86400LL + h * 3600LL + mi * 60LL + s;
            return sec * 1000LL + ms - static_cast<Int64>(tz_hours) * 3600LL * 1000LL;
        } catch (...) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

String format_iso8601_cn(Int64 epoch_ms) {
    const Int64 local_ms = epoch_ms + 8LL * 3600LL * 1000LL;
    const Int64 sec = local_ms / 1000LL;
    const int ms = static_cast<int>(local_ms % 1000LL);
    const Int64 days = sec / 86400LL;
    const int rem = static_cast<int>(sec % 86400LL);
    const int h = rem / 3600;
    const int mi = (rem % 3600) / 60;
    const int s = rem % 60;
    Int64 z = days + 719468;
    const Int64 era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const Int64 y = static_cast<Int64>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;
    const int year = static_cast<int>(m <= 2 ? y + 1 : y);
    std::ostringstream oss;
    oss << std::setfill('0') << year << '-' << std::setw(2) << m << '-' << std::setw(2) << d
        << 'T' << std::setw(2) << h << ':' << std::setw(2) << mi << ':' << std::setw(2) << s
        << '.' << std::setw(3) << ms << "+08:00";
    return oss.str();
}

TimeRange parse_time_range_iso(const String& start_iso, const String& end_iso) {
    TimeRange r;
    if (!start_iso.empty()) r.start_ms = parse_timestamp_ms(start_iso);
    if (!end_iso.empty()) r.end_ms = parse_timestamp_ms(end_iso);
    return r;
}

}  // namespace industrial_agent
