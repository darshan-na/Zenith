#pragma once
#include <string>
#include <vector>

struct RSSItem
{
    std::string title;
    std::string description;
    std::string link;
    std::string pub_date; // RFC-822, e.g. "Fri, 19 Dec 2025 00:00:00 GMT"
};

struct RSSChannel
{
    std::string title;
    std::string link;        // site URL
    std::string description;
    std::string feed_url;    // absolute URL of rss.xml itself
    std::string last_build_date; // RFC-822; empty means "now"
};

class RSSGenerator
{
public:
    static void generate_rss(const RSSChannel &channel, const std::vector<RSSItem> &items,
                             const std::string &output_path);
};
