#pragma once

#include <map>
#include <string>
#include <vector>

// Get a map of tags and their frequencies from a comma-separated string
std::map<std::string, int> get_tags_from_string(const std::string &tags_str);

// Split a comma-separated tag string into an ordered, de-duplicated list.
// All whitespace is removed from each tag ("Load Balancers" -> "LoadBalancers") so that
// tag page URLs stay identical to the ones the site has always generated.
std::vector<std::string> split_tags(const std::string &tags_str);

// Split a comma-separated list, trimming each item but keeping inner spaces.
std::vector<std::string> split_list(const std::string &list_str);

std::string trim(const std::string &s);
std::string to_lower(std::string s);
bool is_truthy(const std::string &value);

// Escape text for safe use inside HTML element content and attribute values.
std::string html_escape(const std::string &s);

// Remove HTML tags, keeping only text.
std::string strip_tags(const std::string &html);

// Estimated reading time in minutes for rendered HTML (prose and code weighted differently).
int reading_minutes(const std::string &html);

// Dates are written as YYYY-MM-DD (posts) or YYYY-MM (projects).
//   style "long"  -> "Dec 19, 2025"  (or "Dec 2025" when there is no day)
//   style "short" -> "Dec 19"
//   style "month" -> "Dec 2025"
//   style "year"  -> "2025"
// Anything that does not parse is returned unchanged.
std::string format_date(const std::string &iso, const std::string &style);
std::string date_year(const std::string &iso);

// RFC-822 date for RSS. Returns an empty string if the date does not parse.
std::string rfc822_date(const std::string &iso);

int current_year();

// Short, stable content hash (FNV-1a, hex) used for cache-busting asset URLs.
std::string short_hash(const std::string &data);
