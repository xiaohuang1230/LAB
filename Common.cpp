#include "Common.h"

#include <cstdio>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace lab {
namespace dateutil {
namespace {
bool isDigit(char c) { return c >= '0' && c <= '9'; }

int number(const std::string& s, int pos, int len) {
    int value = 0;
    for (int i = pos; i < pos + len; ++i) value = value * 10 + (s[i] - '0');
    return value;
}
} // namespace

bool isValid(const std::string& s) {
    if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
    for (int i = 0; i < 10; ++i) {
        if (i == 4 || i == 7) continue;
        if (!isDigit(s[i])) return false;
    }

    const int year = number(s, 0, 4);
    const int month = number(s, 5, 2);
    const int day = number(s, 8, 2);
    if (year < 1 || month < 1 || month > 12) return false;

    static const int daysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int limit = daysInMonth[month - 1];
    if (month == 2) {
        const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
        if (leap) limit = 29;
    }
    return day >= 1 && day <= limit;
}

std::string today() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    std::ostringstream out;
    out << std::put_time(&local, "%Y-%m-%d");
    return out.str();
}

} // namespace dateutil
} // namespace lab
