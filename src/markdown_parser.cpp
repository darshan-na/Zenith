#include "includes/markdown_parser.h"
#include <cmark-gfm.h>
#include <regex>
#include <algorithm>

// Create a GitHub-like slug from a heading text
static std::string slugify(const std::string &text) {
    std::string s;
    s.reserve(text.size());
    // Lowercase and normalize
    for (char c : text) {
        unsigned char uc = static_cast<unsigned char>(c);
        char lc = static_cast<char>(std::tolower(uc));
        // Remove backticks and quotes
        if (lc == '`' || lc == '"' || lc == '\'' ) continue;
        // Replace spaces with dashes
        if (std::isspace(uc)) {
            s.push_back('-');
            continue;
        }
        // Keep alnum and dashes; map em-dash/— to '-'
        if ((lc >= 'a' && lc <= 'z') || (lc >= '0' && lc <= '9')) {
            s.push_back(lc);
        } else if (lc == '-' || lc == '_') {
            s.push_back('-');
        } else if (uc == 0xE2 /* UTF-8 start for em dash, simplistic */) {
            s.push_back('-');
        } else if (lc == '/') {
            s.push_back('-');
        } else {
            // drop other punctuation
        }
    }
    // Collapse multiple dashes
    std::string out;
    out.reserve(s.size());
    bool prevDash = false;
    for (char c : s) {
        if (c == '-') {
            if (!prevDash) {
                out.push_back(c);
                prevDash = true;
            }
        } else {
            out.push_back(c);
            prevDash = false;
        }
    }
    // Trim leading/trailing dashes
    size_t start = 0;
    while (start < out.size() && out[start] == '-') start++;
    size_t end = out.size();
    while (end > start && out[end - 1] == '-') end--;
    return out.substr(start, end - start);
}

// Inject id attributes into h1..h6 headings when missing
static std::string add_heading_ids(const std::string &html) {
    std::string result = html;
    // Regex to find headings without id: <hN>(inner)</hN>
    std::regex heading_no_id(R"(<h([1-6])>([\s\S]*?)</h\1>)", std::regex::icase);
    // Regex to find headings with id: <hN id="...">(inner)</hN> (skip these)
    std::regex heading_with_id(R"(<h([1-6])[^>]*\sid=\"[^\"]+\"[^>]*>([\s\S]*?)</h\1>)", std::regex::icase);

    // First, skip ones that already have id
    // We'll replace only matches of heading_no_id
    std::smatch m;
    std::string updated;
    updated.reserve(result.size());
    std::string::const_iterator searchStart(result.cbegin());
    while (std::regex_search(searchStart, result.cend(), m, heading_no_id)) {
        // Append text before match
        updated.append(searchStart, m.prefix().second);
        std::string level = m[1].str();
        std::string inner = m[2].str();

        // Ensure we don't double-handle if this match actually had id (regex choice avoids it)
        // Compute slug from stripped inner text (remove HTML tags inside heading)
        std::string innerText = std::regex_replace(inner, std::regex(R"(<[^>]+>)"), "");
        std::string id = slugify(innerText);
        // Build replacement with id
        updated.append("<h" + level + " id=\"" + id + "\">" + inner + "</h" + level + ">");
        searchStart = m.suffix().first;
    }
    // Append the rest
    updated.append(searchStart, result.cend());
    return updated;
}

// Parse the markdown content and convert it to HTML
std::string MarkdownParser::parse_markdown(const std::string& markdown) {
    auto content = markdown.c_str();
    cmark_node* doc = cmark_parse_document(content, markdown.size(), CMARK_OPT_DEFAULT);
    char* html = cmark_render_html(doc, CMARK_OPT_UNSAFE, nullptr);
    std::string result(html);
    // Add ids to headings so in-page anchors work
    result = add_heading_ids(result);
    cmark_node_free(doc);
    free(html);
    return result;
}

// Extract the metadata section from the markdown content
std::map<std::string, std::string> MarkdownParser::extract_front_matter(std::string& markdown) {
    std::map<std::string, std::string> metadata;
    std::regex front_matter_regex(R"(---\n([\s\S]*?)\n---\n)");
    std::smatch match;
    if (std::regex_search(markdown, match, front_matter_regex)) {
        std::string front_matter = match[1].str();
        markdown = match.suffix().str();
        std::regex key_value_regex(R"((\w+):\s*(.+))");
        auto begin = std::sregex_iterator(front_matter.begin(), front_matter.end(), key_value_regex);
        auto end = std::sregex_iterator();
        for (auto i = begin; i != end; ++i) {
            metadata[(*i)[1].str()] = (*i)[2].str();
        }
    }
    return metadata;
}