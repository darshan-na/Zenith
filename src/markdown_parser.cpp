#include "includes/markdown_parser.h"
#include "includes/utils.h"
#include <cmark-gfm.h>
#include <cmark-gfm-core-extensions.h>
#include <cmark-gfm-extension_api.h>
#include <algorithm>
#include <iostream>
#include <regex>
#include <sstream>

// Create a GitHub-like slug from a heading text.
// NOTE: existing posts link to these ids from their tables of contents, so the
// algorithm must stay as it is.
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

// Inject unique id attributes into h1..h6 headings, and a hover "#" permalink into h2..h4.
static std::string add_heading_ids(const std::string &html) {
    static const std::regex heading_no_id(R"(<h([1-6])>([\s\S]*?)</h\1>)", std::regex::icase);
    static const std::regex any_tag(R"(<[^>]+>)");

    std::map<std::string, int> seen;
    std::string updated;
    updated.reserve(html.size() + html.size() / 10);
    std::smatch m;
    std::string::const_iterator searchStart(html.cbegin());
    while (std::regex_search(searchStart, html.cend(), m, heading_no_id)) {
        updated.append(searchStart, m.prefix().second);
        std::string level = m[1].str();
        std::string inner = m[2].str();

        std::string id = slugify(std::regex_replace(inner, any_tag, ""));
        if (id.empty()) id = "section";
        int n = seen[id]++;
        if (n > 0) id += "-" + std::to_string(n);  // same scheme as GitHub: foo, foo-1, foo-2

        std::string anchor;
        if (level == "2" || level == "3" || level == "4")
            anchor = "<a class=\"anchor\" href=\"#" + id + "\" aria-hidden=\"true\" tabindex=\"-1\">#</a>";
        updated.append("<h" + level + " id=\"" + id + "\">" + inner + anchor + "</h" + level + ">");
        searchStart = m.suffix().first;
    }
    updated.append(searchStart, html.cend());
    return updated;
}

// Wrap tables so wide ones scroll horizontally instead of breaking the layout.
static std::string wrap_tables(std::string html) {
    const std::string open = "<table>", close = "</table>";
    const std::string wrap_open = "<div class=\"table-wrap\">", wrap_close = "</div>";
    size_t pos = 0;
    while ((pos = html.find(open, pos)) != std::string::npos) {
        html.insert(pos, wrap_open);
        pos += wrap_open.size() + open.size();
    }
    pos = 0;
    while ((pos = html.find(close, pos)) != std::string::npos) {
        pos += close.size();
        html.insert(pos, wrap_close);
        pos += wrap_close.size();
    }
    return html;
}

// Lazy-load images that don't already specify a loading strategy.
static std::string lazy_images(std::string html) {
    const std::string attrs = " loading=\"lazy\" decoding=\"async\"";
    size_t pos = 0;
    while ((pos = html.find("<img", pos)) != std::string::npos) {
        size_t end = html.find('>', pos);
        if (end == std::string::npos) break;
        if (html.substr(pos, end - pos).find("loading=") == std::string::npos) {
            html.insert(pos + 4, attrs);
            end += attrs.size();
        }
        pos = end;
    }
    return html;
}

struct CalloutType { const char *key; const char *cls; const char *label; };
static const CalloutType kCalloutTypes[] = {
    {"note", "note", "Note"},          {"info", "note", "Note"},
    {"tip", "tip", "Tip"},             {"hint", "tip", "Tip"},
    {"important", "important", "Important"},
    {"warning", "warning", "Warning"},
    {"caution", "caution", "Caution"}, {"danger", "caution", "Danger"},
};

// Turn  > [!TYPE] optional title  blockquotes into <div class="callout callout-type"> blocks.
static void transform_callouts(cmark_node *root) {
    std::vector<cmark_node *> quotes;
    cmark_iter *it = cmark_iter_new(root);
    cmark_event_type ev;
    while ((ev = cmark_iter_next(it)) != CMARK_EVENT_DONE) {
        cmark_node *n = cmark_iter_get_node(it);
        if (ev == CMARK_EVENT_ENTER && cmark_node_get_type(n) == CMARK_NODE_BLOCK_QUOTE)
            quotes.push_back(n);
    }
    cmark_iter_free(it);

    static const std::regex marker(R"(^\s*\[!([A-Za-z]+)\][ \t]*(.*)$)");
    for (cmark_node *bq : quotes) {
        cmark_node *para = cmark_node_first_child(bq);
        if (!para || cmark_node_get_type(para) != CMARK_NODE_PARAGRAPH) continue;

        // The marker is plain text on the first line; cmark may split it over several text nodes.
        std::string first_line;
        std::vector<cmark_node *> consumed;
        cmark_node *line_break = nullptr;
        for (cmark_node *c = cmark_node_first_child(para); c; c = cmark_node_next(c)) {
            cmark_node_type t = cmark_node_get_type(c);
            if (t == CMARK_NODE_TEXT) {
                first_line += cmark_node_get_literal(c);
                consumed.push_back(c);
            } else {
                if (t == CMARK_NODE_SOFTBREAK || t == CMARK_NODE_LINEBREAK) line_break = c;
                break;
            }
        }
        std::smatch m;
        if (!std::regex_match(first_line, m, marker)) continue;
        const CalloutType *type = nullptr;
        for (const auto &ct : kCalloutTypes)
            if (to_lower(m[1].str()) == ct.key) type = &ct;
        if (!type) continue;

        std::string title = trim(m[2].str());
        if (title.empty()) title = type->label;

        cmark_node *box = cmark_node_new(CMARK_NODE_CUSTOM_BLOCK);
        std::string on_enter = std::string("<div class=\"callout callout-") + type->cls + "\">\n" +
                               "<p class=\"callout-title\">" + html_escape(title) + "</p>";
        cmark_node_set_on_enter(box, on_enter.c_str());
        cmark_node_set_on_exit(box, "</div>");

        for (cmark_node *c : consumed) { cmark_node_unlink(c); cmark_node_free(c); }
        if (line_break) { cmark_node_unlink(line_break); cmark_node_free(line_break); }
        if (!cmark_node_first_child(para)) { cmark_node_unlink(para); cmark_node_free(para); }

        while (cmark_node *c = cmark_node_first_child(bq)) {
            cmark_node_unlink(c);
            cmark_node_append_child(box, c);
        }
        cmark_node_insert_before(bq, box);
        cmark_node_unlink(bq);
        cmark_node_free(bq);
    }
}

// Parse the markdown content and convert it to HTML
std::string MarkdownParser::parse_markdown(const std::string& markdown) {
    cmark_gfm_core_extensions_ensure_registered();

    const int options = CMARK_OPT_UNSAFE | CMARK_OPT_FOOTNOTES;
    cmark_parser *parser = cmark_parser_new(options);
    for (const char *name : {"table", "strikethrough", "autolink", "tasklist"}) {
        if (cmark_syntax_extension *ext = cmark_find_syntax_extension(name))
            cmark_parser_attach_syntax_extension(parser, ext);
    }

    cmark_parser_feed(parser, markdown.c_str(), markdown.size());
    cmark_node *doc = cmark_parser_finish(parser);
    transform_callouts(doc);

    char *html = cmark_render_html(doc, options, cmark_parser_get_syntax_extensions(parser));
    std::string result(html);
    free(html);
    cmark_node_free(doc);
    cmark_parser_free(parser);

    result = add_heading_ids(result);
    result = wrap_tables(result);
    result = lazy_images(result);
    return result;
}

// Extract the front matter block at the top of the file:
//   ---
//   key: value
//   ---
std::map<std::string, std::string> MarkdownParser::extract_front_matter(std::string& markdown,
                                                                        const std::string& source) {
    std::map<std::string, std::string> metadata;

    // Normalise line endings and drop a UTF-8 BOM so files from any editor behave the same.
    markdown.erase(std::remove(markdown.begin(), markdown.end(), '\r'), markdown.end());
    if (markdown.rfind("\xEF\xBB\xBF", 0) == 0) markdown.erase(0, 3);

    size_t start = markdown.find_first_not_of("\n");
    if (start == std::string::npos || markdown.compare(start, 4, "---\n") != 0) return metadata;
    size_t body = start + 4;
    size_t end = markdown.find("\n---", body - 1);
    if (end == std::string::npos) return metadata;
    size_t after = markdown.find('\n', end + 4);
    std::string front_matter = markdown.substr(body, end - body + 1);
    markdown = after == std::string::npos ? "" : markdown.substr(after + 1);

    static const std::regex key_value(R"(^\s*([A-Za-z0-9_-]+)\s*:\s*(.*)$)");
    std::stringstream lines(front_matter);
    std::string line;
    while (std::getline(lines, line)) {
        std::smatch m;
        if (trim(line).empty() || trim(line)[0] == '#' || !std::regex_match(line, m, key_value)) continue;
        std::string key = m[1].str();
        std::string value = trim(m[2].str());
        if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') && value.back() == value.front())
            value = value.substr(1, value.size() - 2);
        if (value.empty()) continue;
        if (metadata.count(key))
            std::cerr << "warning: " << source << ": '" << key << "' is set twice; using the last one\n";
        metadata[key] = value;
    }
    return metadata;
}
