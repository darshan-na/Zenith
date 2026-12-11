#include "includes/utils.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <set>
#include <sstream>

namespace
{
const char *kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

struct Ymd
{
    int y = 0, m = 0, d = 0;
};

// Parses YYYY-MM-DD or YYYY-MM (anything after the day, e.g. a time, is ignored).
bool parse_ymd(const std::string &iso, Ymd &out)
{
    int y = 0, m = 0, d = 0;
    int n = std::sscanf(iso.c_str(), "%4d-%2d-%2d", &y, &m, &d);
    if (n < 2 || y < 1900 || m < 1 || m > 12)
        return false;
    if (n == 3 && (d < 1 || d > 31))
        return false;
    out = {y, m, n == 3 ? d : 0};
    return true;
}
} // namespace

std::map<std::string, int> get_tags_from_string(const std::string &tags_str)
{
    std::map<std::string, int> tags;
    for (const auto &tag : split_tags(tags_str))
        tags[tag]++;
    return tags;
}

std::vector<std::string> split_tags(const std::string &tags_str)
{
    std::vector<std::string> tags;
    std::set<std::string> seen;
    std::stringstream ss(tags_str);
    std::string tag;
    while (std::getline(ss, tag, ','))
    {
        tag.erase(std::remove_if(tag.begin(), tag.end(), [](unsigned char c)
                                 { return std::isspace(c); }),
                  tag.end());
        if (!tag.empty() && seen.insert(tag).second)
            tags.push_back(tag);
    }
    return tags;
}

std::vector<std::string> split_list(const std::string &list_str)
{
    std::vector<std::string> items;
    std::stringstream ss(list_str);
    std::string item;
    while (std::getline(ss, item, ','))
    {
        item = trim(item);
        if (!item.empty())
            items.push_back(item);
    }
    return items;
}

std::string trim(const std::string &s)
{
    size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b])))
        b++;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1])))
        e--;
    return s.substr(b, e - b);
}

std::string to_lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c)
                   { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool is_truthy(const std::string &value)
{
    std::string v = to_lower(trim(value));
    return v == "true" || v == "yes" || v == "1" || v == "on";
}

std::string html_escape(const std::string &s)
{
    std::string out;
    out.reserve(s.size() + s.size() / 8);
    for (char c : s)
    {
        switch (c)
        {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\'': out += "&#39;"; break;
        default: out += c;
        }
    }
    return out;
}

std::string strip_tags(const std::string &html)
{
    std::string out;
    out.reserve(html.size());
    bool in_tag = false;
    for (char c : html)
    {
        if (c == '<')
            in_tag = true;
        else if (c == '>' && in_tag)
        {
            in_tag = false;
            out += ' ';
        }
        else if (!in_tag)
            out += c;
    }
    return out;
}

static int count_words(const std::string &text)
{
    int words = 0;
    bool in_word = false;
    for (char c : text)
    {
        bool space = std::isspace(static_cast<unsigned char>(c));
        if (!space && !in_word)
            words++;
        in_word = !space;
    }
    return words;
}

int reading_minutes(const std::string &html)
{
    // Prose is read at ~238 words/minute; code is skimmed (~1.5s per line).
    std::string prose;
    int code_lines = 0;
    size_t pos = 0;
    while (true)
    {
        size_t start = html.find("<pre", pos);
        if (start == std::string::npos)
        {
            prose.append(html, pos, std::string::npos);
            break;
        }
        prose.append(html, pos, start - pos);
        size_t end = html.find("</pre>", start);
        if (end == std::string::npos)
            break;
        code_lines += static_cast<int>(std::count(html.begin() + start, html.begin() + end, '\n'));
        pos = end + 6;
    }
    double minutes = count_words(strip_tags(prose)) / 238.0 + code_lines * 1.5 / 60.0;
    return std::max(1, static_cast<int>(std::lround(minutes)));
}

std::string format_date(const std::string &iso, const std::string &style)
{
    Ymd d;
    if (!parse_ymd(iso, d))
        return iso;
    const std::string mon = kMonths[d.m - 1];
    const std::string year = std::to_string(d.y);
    if (style == "year")
        return year;
    if (style == "month" || d.d == 0)
        return mon + " " + year;
    if (style == "short")
        return mon + " " + std::to_string(d.d);
    return mon + " " + std::to_string(d.d) + ", " + year;
}

std::string date_year(const std::string &iso)
{
    Ymd d;
    return parse_ymd(iso, d) ? std::to_string(d.y) : std::string();
}

std::string rfc822_date(const std::string &iso)
{
    Ymd d;
    if (!parse_ymd(iso, d))
        return "";
    std::tm tm{};
    tm.tm_year = d.y - 1900;
    tm.tm_mon = d.m - 1;
    tm.tm_mday = d.d ? d.d : 1;
    std::time_t t = timegm(&tm); // normalises and fills in the weekday
    std::tm out{};
    gmtime_r(&t, &out);
    char buf[64];
    std::strftime(buf, sizeof(buf), "%a, %d %b %Y %H:%M:%S GMT", &out);
    return buf;
}

int current_year()
{
    std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    return tm.tm_year + 1900;
}

std::string short_hash(const std::string &data)
{
    uint32_t h = 2166136261u;
    for (unsigned char c : data)
    {
        h ^= c;
        h *= 16777619u;
    }
    char buf[9];
    std::snprintf(buf, sizeof(buf), "%08x", h);
    return buf;
}
