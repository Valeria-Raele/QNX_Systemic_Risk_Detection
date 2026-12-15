#ifndef MATH_CALENDAR_UTILS_HPP
#define MATH_CALENDAR_UTILS_HPP

#include "types.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace b13
{

bool is_finite(double v);
bool is_close(double a, double b, double rtol = 1e-5, double atol = 1e-8);

double mean_valid(const std::vector<double>& vals);
double std_ddof1(const std::vector<double>& vals);
double quantile_linear(std::vector<double> vals, double q);
double median_valid(std::vector<double> vals);
double rate_pct(const std::vector<std::optional<bool>>& flags);
double pct(double num, double den);

std::string trim(const std::string& s);
std::string to_lower_ascii(const std::string& s);
std::string to_upper_ascii(const std::string& s);
std::string normalize_date(const std::string& s);
double parse_double_or_nan(const std::string& s);
int parse_int_or_default(const std::string& s, int def = 0);
std::optional<bool> parse_optional_bool(const std::string& s);
bool to_bool_strict(const std::string& s);
bool is_yes_str(const std::string& s);

std::int64_t days_from_civil(int y, unsigned m, unsigned d);
void civil_from_days(std::int64_t z, int& y, unsigned& m, unsigned& d);
int day_of_week(int y, unsigned m, unsigned d); // 0=Sun..6=Sat

std::int64_t parse_utc_timestamp_sec(const std::string& s);
std::string format_utc_timestamp(std::int64_t epoch_sec);
std::string format_date_dmy(const std::string& date_ymd);

bool is_us_eastern_dst_utc(std::int64_t epoch_sec);
std::int64_t ny_local_to_utc_sec(const std::string& date_ymd, const std::string& clock_hm);
std::string utc_to_ny_clock_hm(std::int64_t epoch_sec);
std::string extract_clock_hm_from_et(const std::string& timestamp_et);

std::vector<SessionInfo> build_xnys_sessions_2026();

std::string direction_str(double x);
std::string state_bool_str(std::optional<bool> x);
std::string fmt_num(double v, int digits = 2);
std::string fmt_bool_yes_no(std::optional<bool> v);
std::string count_pair_str(std::optional<int> a, std::optional<int> b);

std::string fmt_csv_double(double v, int precision = 15);
std::string fmt_csv_opt_bool(std::optional<bool> v);
std::string fmt_csv_opt_int(std::optional<int> v);
std::string html_escape(const std::string& s);

} // namespace b13

#endif