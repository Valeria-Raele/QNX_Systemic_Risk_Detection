#include "math_calendar_utils.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <sstream>

namespace b13
{

bool is_finite(double v)
{
    return std::isfinite(v);
}

bool is_close(double a, double b, double rtol, double atol)
{
    if (!is_finite(a) || !is_finite(b))
    {
        return false;
    }
    return std::fabs(a - b) <= (atol + rtol * std::fabs(b));
}

double mean_valid(const std::vector<double>& vals)
{
    double sum = 0.0;
    std::size_t count = 0;
    for (double v : vals)
    {
        if (is_finite(v))
        {
            sum += v;
            ++count;
        }
    }
    return count > 0 ? (sum / static_cast<double>(count)) : nan_val();
}

double std_ddof1(const std::vector<double>& vals)
{
    std::vector<double> clean;
    clean.reserve(vals.size());
    for (double v : vals)
    {
        if (is_finite(v))
        {
            clean.push_back(v);
        }
    }
    if (clean.size() < 2)
    {
        return nan_val();
    }
    const double mu = mean_valid(clean);
    double sq_sum = 0.0;
    for (double v : clean)
    {
        const double d = v - mu;
        sq_sum += d * d;
    }
    return std::sqrt(sq_sum / static_cast<double>(clean.size() - 1));
}

double quantile_linear(std::vector<double> vals, double q)
{
    std::vector<double> clean;
    clean.reserve(vals.size());
    for (double v : vals)
    {
        if (is_finite(v))
        {
            clean.push_back(v);
        }
    }
    if (clean.empty())
    {
        return nan_val();
    }
    std::sort(clean.begin(), clean.end());
    if (clean.size() == 1)
    {
        return clean[0];
    }
    if (q <= 0.0)
    {
        return clean.front();
    }
    if (q >= 1.0)
    {
        return clean.back();
    }
    const double pos = q * static_cast<double>(clean.size() - 1);
    const std::size_t lo = static_cast<std::size_t>(std::floor(pos));
    const std::size_t hi = static_cast<std::size_t>(std::ceil(pos));
    const double frac = pos - static_cast<double>(lo);
    return clean[lo] + frac * (clean[hi] - clean[lo]);
}

double median_valid(std::vector<double> vals)
{
    return quantile_linear(std::move(vals), 0.5);
}

double rate_pct(const std::vector<std::optional<bool>>& flags)
{
    std::size_t valid = 0;
    std::size_t trues = 0;
    for (const auto& f : flags)
    {
        if (f.has_value())
        {
            ++valid;
            if (*f)
            {
                ++trues;
            }
        }
    }
    if (valid == 0)
    {
        return nan_val();
    }
    return 100.0 * static_cast<double>(trues) / static_cast<double>(valid);
}

double pct(double num, double den)
{
    return (den != 0.0) ? (100.0 * num / den) : nan_val();
}

std::string trim(const std::string& s)
{
    std::size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b])))
    {
        ++b;
    }
    std::size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1])))
    {
        --e;
    }
    return s.substr(b, e - b);
}

std::string to_lower_ascii(const std::string& s)
{
    std::string out = s;
    for (char& c : out)
    {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string to_upper_ascii(const std::string& s)
{
    std::string out = s;
    for (char& c : out)
    {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string normalize_date(const std::string& s)
{
    const std::string t = trim(s);
    if (t.size() >= 10 && t[4] == '-' && t[7] == '-')
    {
        return t.substr(0, 10);
    }
    return t;
}

double parse_double_or_nan(const std::string& s)
{
    const std::string t = trim(s);
    if (t.empty())
    {
        return nan_val();
    }
    const std::string low = to_lower_ascii(t);
    if (low == "nan" || low == "none" || low == "na" ||
        low == "n/a" || low == "<na>" || low == "null" || low == "nat")
    {
        return nan_val();
    }
    char* end_ptr = nullptr;
    const double val = std::strtod(t.c_str(), &end_ptr);
    if (end_ptr == t.c_str() || *end_ptr != '\0')
    {
        return nan_val();
    }
    return std::isfinite(val) ? val : nan_val();
}

int parse_int_or_default(const std::string& s, int def)
{
    const std::string t = trim(s);
    if (t.empty())
    {
        return def;
    }
    const double d = parse_double_or_nan(t);
    if (!is_finite(d))
    {
        return def;
    }
    return static_cast<int>(std::llround(d));
}

std::optional<bool> parse_optional_bool(const std::string& s)
{
    const std::string low = to_lower_ascii(trim(s));
    if (low.empty() || low == "nan" || low == "none" ||
        low == "na" || low == "<na>" || low == "null" || low == "not_evaluable")
    {
        return std::nullopt;
    }
    if (low == "true" || low == "1" || low == "1.0" ||
        low == "si" || low == "yes")
    {
        return true;
    }
    if (low == "false" || low == "0" || low == "0.0" || low == "no")
    {
        return false;
    }
    return std::nullopt;
}

bool to_bool_strict(const std::string& s)
{
    const std::string low = to_lower_ascii(trim(s));
    if (low.empty() || low == "nan" || low == "none" ||
        low == "na" || low == "<na>" || low == "null")
    {
        return false;
    }
    if (low == "true" || low == "1" || low == "1.0" ||
        low == "si" || low == "s\xc3\xac" || low == "yes")
    {
        return true;
    }
    if (low == "false" || low == "0" || low == "0.0" || low == "no")
    {
        return false;
    }
    return true;
}

bool is_yes_str(const std::string& s)
{
    const std::string up = to_upper_ascii(trim(s));
    return up == "TRUE" || up == "1" || up == "SI" || up == "YES";
}

std::int64_t days_from_civil(int y, unsigned m, unsigned d)
{
    y -= (m <= 2) ? 1 : 0;
    const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

void civil_from_days(std::int64_t z, int& y, unsigned& m, unsigned& d)
{
    z += 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = static_cast<int>(yoe) + static_cast<int>(era) * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp + (mp < 10 ? 3 : -9);
    y += (m <= 2) ? 1 : 0;
}

int day_of_week(int y, unsigned m, unsigned d)
{
    const std::int64_t z = days_from_civil(y, m, d);
    return static_cast<int>((z >= -4 ? (z + 4) % 7 : (z + 5) % 7 + 6));
}

std::int64_t parse_utc_timestamp_sec(const std::string& s)
{
    const std::string t = trim(s);
    if (t.size() < 10)
    {
        return 0;
    }
    int y = 0;
    unsigned m = 0;
    unsigned d = 0;
    int hh = 0;
    int mm = 0;
    int ss = 0;

    if (std::sscanf(t.c_str(), "%d-%u-%u", &y, &m, &d) != 3)
    {
        return 0;
    }

    if (t.size() >= 19 && (t[10] == ' ' || t[10] == 'T'))
    {
        std::sscanf(t.c_str() + 11, "%d:%d:%d", &hh, &mm, &ss);
    }

    std::int64_t epoch = days_from_civil(y, m, d) * 86400LL +
                         static_cast<std::int64_t>(hh) * 3600LL +
                         static_cast<std::int64_t>(mm) * 60LL +
                         static_cast<std::int64_t>(ss);

    // Handle optional "+HH:MM" / "-HH:MM" / "+HHMM" / "-HHMM" suffix after position 19
    const std::size_t tz_pos = t.find_first_of("+-", 19);
    if (tz_pos != std::string::npos)
    {
        const int sign = (t[tz_pos] == '-') ? -1 : 1;
        int off_h = 0;
        int off_m = 0;
        if (std::sscanf(t.c_str() + tz_pos + 1, "%d:%d", &off_h, &off_m) >= 1)
        {
            epoch -= sign * (off_h * 3600LL + off_m * 60LL);
        }
    }

    return epoch;
}

std::string format_utc_timestamp(std::int64_t epoch_sec)
{
    std::int64_t days = epoch_sec / 86400LL;
    std::int64_t rem = epoch_sec % 86400LL;
    if (rem < 0)
    {
        rem += 86400LL;
        --days;
    }
    int y = 0;
    unsigned m = 0;
    unsigned d = 0;
    civil_from_days(days, y, m, d);

    const int hh = static_cast<int>(rem / 3600LL);
    const int mm = static_cast<int>((rem % 3600LL) / 60LL);
    const int ss = static_cast<int>(rem % 60LL);

    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02u-%02u %02d:%02d:%02d",
                  y, m, d, hh, mm, ss);
    return std::string(buf);
}

std::string format_date_dmy(const std::string& date_ymd)
{
    const std::string d = normalize_date(date_ymd);
    if (d.size() != 10)
    {
        return d;
    }
    return d.substr(8, 2) + "/" + d.substr(5, 2) + "/" + d.substr(0, 4);
}

bool is_us_eastern_dst_utc(std::int64_t epoch_sec)
{
    std::int64_t days = epoch_sec / 86400LL;
    if (epoch_sec % 86400LL < 0)
    {
        --days;
    }
    int y = 0;
    unsigned m = 0;
    unsigned d = 0;
    civil_from_days(days, y, m, d);

    // Second Sunday of March: 07:00 UTC (02:00 EST)
    const int mar1_dow = day_of_week(y, 3, 1);
    const unsigned mar_first_sun = static_cast<unsigned>(1 + (7 - mar1_dow) % 7);
    const unsigned mar_second_sun = mar_first_sun + 7;
    const std::int64_t dst_start_utc = days_from_civil(y, 3, mar_second_sun) * 86400LL + 7LL * 3600LL;

    // First Sunday of November: 06:00 UTC (02:00 EDT)
    const int nov1_dow = day_of_week(y, 11, 1);
    const unsigned nov_first_sun = static_cast<unsigned>(1 + (7 - nov1_dow) % 7);
    const std::int64_t dst_end_utc = days_from_civil(y, 11, nov_first_sun) * 86400LL + 6LL * 3600LL;

    return epoch_sec >= dst_start_utc && epoch_sec < dst_end_utc;
}

std::int64_t ny_local_to_utc_sec(const std::string& date_ymd, const std::string& clock_hm)
{
    int y = 0;
    unsigned m = 0;
    unsigned d = 0;
    int hh = 0;
    int mm = 0;
    std::sscanf(date_ymd.c_str(), "%d-%u-%u", &y, &m, &d);
    std::sscanf(clock_hm.c_str(), "%d:%d", &hh, &mm);

    const std::int64_t local_sec = days_from_civil(y, m, d) * 86400LL +
                                   static_cast<std::int64_t>(hh) * 3600LL +
                                   static_cast<std::int64_t>(mm) * 60LL;
    const std::int64_t cand_edt = local_sec + 4LL * 3600LL;
    if (is_us_eastern_dst_utc(cand_edt))
    {
        return cand_edt;
    }
    return local_sec + 5LL * 3600LL;
}

std::string utc_to_ny_clock_hm(std::int64_t epoch_sec)
{
    const std::int64_t offset = is_us_eastern_dst_utc(epoch_sec) ? 4LL * 3600LL : 5LL * 3600LL;
    const std::int64_t local = epoch_sec - offset;
    std::int64_t rem = local % 86400LL;
    if (rem < 0)
    {
        rem += 86400LL;
    }
    const int hh = static_cast<int>(rem / 3600LL);
    const int mm = static_cast<int>((rem % 3600LL) / 60LL);
    char buf[8];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", hh, mm);
    return std::string(buf);
}

std::string extract_clock_hm_from_et(const std::string& timestamp_et)
{
    const std::string t = trim(timestamp_et);
    if (t.size() >= 16 && (t[10] == ' ' || t[10] == 'T'))
    {
        return t.substr(11, 5);
    }
    if (t.size() >= 5 && t[2] == ':')
    {
        return t.substr(0, 5);
    }
    return "";
}

std::vector<SessionInfo> build_xnys_sessions_2026()
{
    const std::int64_t start_day = days_from_civil(2026, 10, 7);
    const std::int64_t end_day = days_from_civil(2026, 12, 4);

    std::vector<SessionInfo> sessions;
    std::string prev_session = "2026-10-06";

    for (std::int64_t day = start_day; day <= end_day; ++day)
    {
        int y = 0;
        unsigned m = 0;
        unsigned d = 0;
        civil_from_days(day, y, m, d);
        const int dow = day_of_week(y, m, d);
        if (dow == 0 || dow == 6)
        {
            continue;
        }

        char buf[16];
        std::snprintf(buf, sizeof(buf), "%04d-%02u-%02u", y, m, d);
        const std::string ymd(buf);

        // Thanksgiving 2026: Thursday 2026-11-26 (closed)
        if (ymd == "2026-11-26")
        {
            continue;
        }

        const std::string close_et = (ymd == "2026-11-27") ? "13:00" : "16:00";

        SessionInfo info;
        info.session_date = ymd;
        info.previous_session_date = prev_session;
        info.open_utc = ny_local_to_utc_sec(ymd, "09:30");
        info.close_et = close_et;
        info.close_utc = ny_local_to_utc_sec(ymd, close_et);

        sessions.push_back(info);
        prev_session = ymd;
    }

    return sessions;
}

std::string direction_str(double x)
{
    if (!is_finite(x)) return "NOT_EVALUABLE";
    if (x > 0.0) return "BUY";
    if (x < 0.0) return "SELL";
    if (x == 0.0) return "HOLD";
    return "NOT_EVALUABLE";
}

std::string state_bool_str(std::optional<bool> x)
{
    if (!x.has_value()) return "NOT_EVALUABLE";
    return *x ? "SI" : "NO";
}

std::string fmt_num(double v, int digits)
{
    if (!is_finite(v))
    {
        return "N/D";
    }
    if (v == 0.0)
    {
        v = 0.0;
    }
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(digits) << v;
    return oss.str();
}

std::string fmt_bool_yes_no(std::optional<bool> v)
{
    if (!v.has_value()) return "N/D";
    return *v ? "YES" : "NO";
}

std::string count_pair_str(std::optional<int> a, std::optional<int> b)
{
    if (!a.has_value() || !b.has_value() || *b == 0)
    {
        return "N/D";
    }
    return std::to_string(*a) + "/" + std::to_string(*b);
}

std::string fmt_csv_double(double v, int precision)
{
    if (!is_finite(v))
    {
        return "";
    }
    if (v == 0.0)
    {
        v = 0.0;
    }
    std::ostringstream oss;
    oss << std::setprecision(precision) << v;
    return oss.str();
}

std::string fmt_csv_opt_bool(std::optional<bool> v)
{
    if (!v.has_value()) return "";
    return *v ? "True" : "False";
}

std::string fmt_csv_opt_int(std::optional<int> v)
{
    if (!v.has_value()) return "";
    return std::to_string(*v);
}

std::string html_escape(const std::string& s)
{
    std::string out;
    out.reserve(s.size());
    for (char c : s)
    {
        switch (c)
        {
            case '&':  out += "&amp;"; break;
            case '<':  out += "&lt;"; break;
            case '>':  out += "&gt;"; break;
            case '"':  out += "&quot;"; break;
            case '\'': out += "&#x27;"; break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

} // namespace b13