#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

// A blog post or project, parsed from one markdown file.
struct Entry {
    std::string source;                     // markdown file path (for messages)
    std::string slug;
    std::string url;                        // site-relative, e.g. /blogs/my-post.html
    std::string title;                      // plain text
    std::string date;                       // as written: YYYY-MM-DD or YYYY-MM
    std::string description;                // plain text
    std::vector<std::string> tags;          // blog posts
    std::vector<std::string> technologies;  // projects
    std::string html;                       // rendered body
    int reading_minutes = 0;
    bool draft = false;
    std::string menu;                       // pages: "header", "footer" or empty
    std::string pdf;                        // pages: optional file linked as "Download PDF"
};

// Site-wide values available to every template.
struct SiteInfo {
    std::string url;            // https://example.com (no trailing slash)
    std::string name;
    std::string author;
    std::string description;
    std::string asset_version;  // cache-buster for css/js
    int year = 0;
    std::string header_links;   // extra nav links from pages with `menu: header`
    std::string footer_links;   // extra footer links from pages with `menu: footer`
};

// Per-page values used by base.html (<title>, meta description, canonical URL, nav state).
struct PageMeta {
    std::string title;          // plain text; empty means "just the site name"
    std::string description;    // plain text; empty falls back to the site description
    std::string path;           // site-relative URL of the page
    std::string section;        // highlights the nav item: "home", "blog", "projects"
    std::string og_type = "website";
};

class PageGenerator {
public:
    PageGenerator(const std::string& template_dir, const SiteInfo& site);

    // Render `template_name` with `data`, wrap it in base.html and write it to `output_path`.
    // Values in `data` are inserted as-is (they are HTML).
    void generate_page(const std::string& template_name,
                       const std::map<std::string, std::string>& data,
                       const PageMeta& meta,
                       const std::string& output_path);

    std::string generate_post_list(const std::vector<const Entry*>& posts,
                                   bool group_by_year, bool show_description) const;
    std::string generate_project_list(const std::vector<const Entry*>& projects) const;
    std::string generate_tag_list(const std::vector<std::string>& tags) const;
    std::string generate_tag_links(const std::vector<std::string>& tags) const;
    std::string generate_post_nav(const Entry* older, const Entry* newer) const;

private:
    std::string template_dir_;
    SiteInfo site_;
    std::map<std::string, std::string> template_cache_;
    std::set<std::string> warned_;

    const std::string& load_template(const std::string& template_name);
    std::string render(const std::string& template_content,
                       const std::map<std::string, std::string>& data,
                       const std::string& template_name);
};
