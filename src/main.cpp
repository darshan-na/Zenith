#include "includes/file_utils.h"
#include "includes/markdown_parser.h"
#include "includes/page_generator.h"
#include "includes/rss_generator.h"
#include "includes/utils.h"
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <yaml-cpp/yaml.h>

namespace fs = std::filesystem;

namespace
{

struct Options
{
    std::string config_path = "config.yaml";
    std::string output_override;
    std::string content_override;
    bool drafts = false;
};

void print_usage()
{
    std::cout << "Usage: zenith [--config FILE] [--content DIR] [--output DIR] [--drafts]\n\n"
                 "  --config FILE   config file to read (default: config.yaml)\n"
                 "  --content DIR   read content (and DIR/images) from here instead of the configured folders\n"
                 "  --output DIR    write the site here instead of the configured output folder\n"
                 "  --drafts        include posts/projects marked `draft: true` (for local preview)\n";
}

bool parse_args(int argc, char **argv, Options &opt)
{
    for (int i = 1; i < argc; ++i)
    {
        std::string arg = argv[i];
        if (arg == "--drafts")
            opt.drafts = true;
        else if (arg == "--config" && i + 1 < argc)
            opt.config_path = argv[++i];
        else if (arg == "--output" && i + 1 < argc)
            opt.output_override = argv[++i];
        else if (arg == "--content" && i + 1 < argc)
            opt.content_override = argv[++i];
        else if (arg == "-h" || arg == "--help")
        {
            print_usage();
            std::exit(0);
        }
        else
        {
            std::cerr << "error: unknown argument '" << arg << "'\n\n";
            print_usage();
            return false;
        }
    }
    return true;
}

bool load_config(const std::string &path, std::map<std::string, std::string> &config)
{
    try
    {
        YAML::Node root = YAML::LoadFile(path);
        for (auto it = root.begin(); it != root.end(); ++it)
            if (it->second.IsScalar())
                config[it->first.as<std::string>()] = it->second.as<std::string>();
        return true;
    }
    catch (const std::exception &e)
    {
        std::cerr << "error: could not read " << path << ": " << e.what() << "\n";
        return false;
    }
}

std::string config_value(const std::map<std::string, std::string> &config,
                         const std::string &key, const std::string &fallback)
{
    auto it = config.find(key);
    return it != config.end() && !trim(it->second).empty() ? trim(it->second) : fallback;
}

// Load every markdown file in `dir` as an Entry, newest first.
// Without `slug:` in the front matter, posts and projects take their URL from the title;
// pages (slug_from_filename) take it from the file name, so pages/resume.md is /resume.html.
std::vector<Entry> load_entries(const std::string &dir, const std::string &url_prefix, bool include_drafts,
                                int &drafts_skipped, int &errors, bool slug_from_filename = false)
{
    std::vector<Entry> entries;
    if (!fs::is_directory(dir))
    {
        std::cerr << "warning: " << dir << " not found\n";
        return entries;
    }

    std::map<std::string, std::string> slug_owner;
    std::vector<fs::path> files;
    for (const auto &f : fs::directory_iterator(dir))
        if (f.path().extension() == ".md")
            files.push_back(f.path());
    std::sort(files.begin(), files.end());

    for (const auto &path : files)
    {
        const std::string source = fs::relative(path, fs::path(dir).parent_path()).string();
        std::string md = FileUtils::read_file(path.string());
        auto meta = MarkdownParser::extract_front_matter(md, source);

        Entry e;
        e.source = source;
        e.title = meta["title"];
        e.date = meta["date"];
        e.description = meta["description"];
        e.draft = meta.count("draft") && is_truthy(meta["draft"]);

        if (e.title.empty())
        {
            std::cerr << "error: " << source << ": missing 'title' in front matter, skipping\n";
            errors++;
            continue;
        }
        if (e.draft && !include_drafts)
        {
            drafts_skipped++;
            continue;
        }
        if (e.date.empty() && !slug_from_filename)
            std::cerr << "warning: " << source << ": missing 'date' (use YYYY-MM-DD)\n";
        else if (!e.date.empty() && format_date(e.date, "long") == e.date)  // pages may leave the date out
            std::cerr << "warning: " << source << ": date '" << e.date << "' is not YYYY-MM-DD\n";
        if (e.description.empty() && !slug_from_filename)
            std::cerr << "warning: " << source << ": missing 'description' (shown in lists, RSS and link previews)\n";

        // `slug:` pins the URL, so a title can be edited without breaking links.
        e.slug = meta.count("slug")       ? FileUtils::slugify(meta["slug"])
                 : slug_from_filename ? FileUtils::slugify(path.stem().string())
                                      : FileUtils::slugify(e.title);
        if (slug_owner.count(e.slug))
        {
            std::cerr << "error: " << source << " has the same URL as " << slug_owner[e.slug]
                      << " (/" << e.slug << ".html); add a different `slug:` to one of them. Skipping.\n";
            errors++;
            continue;
        }
        slug_owner[e.slug] = source;
        e.url = url_prefix + e.slug + ".html";
        e.tags = split_tags(meta["tags"]);
        e.technologies = split_list(meta["technologies"]);
        e.menu = to_lower(meta["menu"]);
        e.pdf = meta["pdf"];
        if (!e.menu.empty() && e.menu != "header" && e.menu != "footer")
            std::cerr << "warning: " << source << ": menu should be 'header' or 'footer', not '" << e.menu << "'\n";
        e.html = MarkdownParser::parse_markdown(md);
        e.reading_minutes = reading_minutes(e.html);
        entries.push_back(std::move(e));
    }

    std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b)
                     { return a.date != b.date ? a.date > b.date : a.title < b.title; });
    return entries;
}

std::vector<const Entry *> pointers(const std::vector<Entry> &entries, size_t limit = SIZE_MAX)
{
    std::vector<const Entry *> out;
    for (size_t i = 0; i < entries.size() && i < limit; ++i)
        out.push_back(&entries[i]);
    return out;
}

void write_sitemap(const SiteInfo &site, const std::vector<Entry> &posts, const std::vector<Entry> &projects,
                   const std::vector<Entry> &pages, const std::vector<std::string> &tags, const std::string &path)
{
    std::string xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                      "<urlset xmlns=\"http://www.sitemaps.org/schemas/sitemap/0.9\">\n";
    auto url = [&](const std::string &loc, const std::string &lastmod = "")
    {
        xml += "  <url><loc>" + html_escape(site.url + loc) + "</loc>";
        if (!lastmod.empty() && format_date(lastmod, "long") != lastmod)
            xml += "<lastmod>" + html_escape(lastmod) + "</lastmod>";
        xml += "</url>\n";
    };
    url("/");
    url("/blogs/", posts.empty() ? "" : posts.front().date);
    for (const auto &p : posts)
        if (!p.draft)
            url(p.url, p.date);
    url("/projects/");
    for (const auto &p : projects)
        if (!p.draft)
            url(p.url, p.date);
    for (const auto &p : pages)
        if (!p.draft)
            url(p.url, p.date);
    for (const auto &t : tags)
        url("/blogs/tag/" + FileUtils::slugify(t) + ".html");
    FileUtils::write_file(path, xml + "</urlset>\n");
}

} // namespace

int main(int argc, char **argv)
{
    Options opt;
    if (!parse_args(argc, argv, opt))
        return 2;

    std::map<std::string, std::string> config;
    if (!load_config(opt.config_path, config))
        return 1;

    const std::string content_dir = opt.content_override.empty() ? config_value(config, "content", "content")
                                                                 : opt.content_override;
    const std::string output_dir = opt.output_override.empty() ? config_value(config, "output", "public")
                                                               : opt.output_override;
    const std::string template_dir = config_value(config, "template", "src/templates");
    const std::string assets_dir = config_value(config, "assets", "assets");
    const std::string images_dir = opt.content_override.empty() ? config_value(config, "images", content_dir + "/images")
                                                                : content_dir + "/images";

    SiteInfo site;
    site.url = config_value(config, "site_url", "https://darshanna.com");
    while (!site.url.empty() && site.url.back() == '/')
        site.url.pop_back();
    site.name = config_value(config, "site_name", "Darshan N A");
    site.author = config_value(config, "author", site.name);
    site.description = config_value(config, "site_description",
                                    "Darshan N A is a software engineer writing about systems programming, "
                                    "Linux internals and distributed systems.");
    site.year = current_year();
    site.asset_version = short_hash(FileUtils::read_file(assets_dir + "/css/styles.css") +
                                    FileUtils::read_file(assets_dir + "/js/scripts.js"));
    const std::string blog_intro = config_value(config, "blog_intro",
                                                "Databases, Linux internals, distributed systems and ML inference, explained in depth.");
    int home_posts = 5;
    try
    {
        home_posts = std::stoi(config_value(config, "home_posts", "5"));
    }
    catch (...)
    {
    }

    if (!fs::is_directory(content_dir))
    {
        std::cerr << "error: content folder '" << content_dir << "' does not exist (check " << opt.config_path << ")\n";
        return 1;
    }
    if (!fs::is_directory(template_dir))
    {
        std::cerr << "error: template folder '" << template_dir << "' does not exist (run zenith from the Zenith folder)\n";
        return 1;
    }

    // Read and validate all content before touching the output folder.
    int drafts_skipped = 0, errors = 0;
    std::vector<Entry> posts = load_entries(content_dir + "/blogs", "/blogs/", opt.drafts, drafts_skipped, errors);
    std::vector<Entry> projects = load_entries(content_dir + "/projects", "/projects/", opt.drafts, drafts_skipped, errors);
    std::vector<Entry> pages;
    if (fs::is_directory(content_dir + "/pages"))
        pages = load_entries(content_dir + "/pages", "/", opt.drafts, drafts_skipped, errors, true);

    // A page can't take a URL the generator already uses.
    static const std::set<std::string> reserved = {"index", "404", "rss", "sitemap", "robots", "blogs", "projects",
                                                   "assets", "images"};
    pages.erase(std::remove_if(pages.begin(), pages.end(), [&](const Entry &p)
                               {
                                   if (!reserved.count(p.slug))
                                       return false;
                                   std::cerr << "error: " << p.source << ": the URL /" << p.slug
                                             << ".html is used by the site itself; rename the file or set `slug:`\n";
                                   errors++;
                                   return true; }),
                pages.end());
    std::sort(pages.begin(), pages.end(), [](const Entry &a, const Entry &b)
              { return to_lower(a.title) < to_lower(b.title); });
    for (const auto &p : pages)
    {
        const std::string link = "<a href=\"" + p.url + "\" data-nav=\"" + p.slug + "\">" + html_escape(p.title) + "</a>\n";
        if (p.menu == "header")
            site.header_links += link;
        else if (p.menu == "footer")
            site.footer_links += link;
    }

    std::map<std::string, std::vector<const Entry *>> posts_by_tag;
    for (const auto &post : posts)
        for (const auto &tag : post.tags)
            posts_by_tag[tag].push_back(&post);
    std::vector<std::string> tags;
    for (const auto &kv : posts_by_tag)
        tags.push_back(kv.first);
    std::sort(tags.begin(), tags.end(), [](const std::string &a, const std::string &b)
              { return to_lower(a) < to_lower(b); });

    // Fresh output folder.
    fs::remove_all(output_dir);
    fs::create_directories(output_dir + "/blogs/tag");
    fs::create_directories(output_dir + "/projects");
    FileUtils::copy_directory(assets_dir, output_dir + "/assets");
    FileUtils::copy_directory(images_dir, output_dir + "/images");
    // content/files/ holds downloads (like the resume PDF), served as-is at /files/.
    if (fs::is_directory(content_dir + "/files"))
        FileUtils::copy_directory(content_dir + "/files", output_dir + "/files");

    PageGenerator page_gen(template_dir, site);
    const std::string draft_badge = "<span class=\"draft-badge\">Draft</span>";

    // Blog posts
    for (size_t i = 0; i < posts.size(); ++i)
    {
        const Entry &post = posts[i];
        const Entry *older = i + 1 < posts.size() ? &posts[i + 1] : nullptr;
        const Entry *newer = i > 0 ? &posts[i - 1] : nullptr;
        page_gen.generate_page("blogs.html",
                               {{"title", html_escape(post.title)},
                                {"date", html_escape(post.date)},
                                {"date_display", format_date(post.date, "long")},
                                {"reading_time", std::to_string(post.reading_minutes) + " min read"},
                                {"draft", post.draft ? draft_badge : ""},
                                {"tags", post.tags.empty() ? "" : "<p class=\"post-tags\">Filed under " + page_gen.generate_tag_links(post.tags) + "</p>"},
                                {"post_nav", page_gen.generate_post_nav(older, newer)},
                                {"content", post.html}},
                               {post.title, post.description, post.url, "blog", "article"},
                               output_dir + post.url);
    }

    // Blog index
    page_gen.generate_page("blogs_index.html",
                           {{"intro", html_escape(blog_intro)},
                            {"topics", page_gen.generate_tag_list(tags)},
                            {"content", page_gen.generate_post_list(pointers(posts), true, true)}},
                           {"Blog", blog_intro, "/blogs/", "blog"},
                           output_dir + "/blogs/index.html");

    // Tag pages
    for (const auto &tag : tags)
    {
        const std::string slug = FileUtils::slugify(tag);
        page_gen.generate_page("tags.html",
                               {{"tag", html_escape(tag)},
                                {"count", std::to_string(posts_by_tag[tag].size())},
                                {"content", page_gen.generate_post_list(posts_by_tag[tag], true, true)}},
                               {"Posts tagged " + tag, "", "/blogs/tag/" + slug + ".html", "blog"},
                               output_dir + "/blogs/tag/" + slug + ".html");
    }

    // Projects
    for (const auto &project : projects)
    {
        std::string tech;
        for (const auto &t : project.technologies)
            tech += (tech.empty() ? "" : "<span class=\"sep\">·</span>") + html_escape(t);
        page_gen.generate_page("projects.html",
                               {{"title", html_escape(project.title)},
                                {"date", html_escape(project.date)},
                                {"date_display", format_date(project.date, "month")},
                                {"technologies", tech},
                                {"draft", project.draft ? draft_badge : ""},
                                {"content", project.html}},
                               {project.title, project.description, project.url, "projects", "article"},
                               output_dir + project.url);
    }
    page_gen.generate_page("projects_index.html",
                           {{"content", page_gen.generate_project_list(pointers(projects))}},
                           {"Projects", "", "/projects/", "projects"},
                           output_dir + "/projects/index.html");

    // Home: the about text followed by the latest posts.
    std::string about_md = FileUtils::read_file(content_dir + "/aboutme.md");
    MarkdownParser::extract_front_matter(about_md, "aboutme.md");
    page_gen.generate_page("aboutme.html",
                           {{"content", MarkdownParser::parse_markdown(about_md)},
                            {"recent_posts", page_gen.generate_post_list(pointers(posts, home_posts), false, false)}},
                           {"", "", "/", "home"},
                           output_dir + "/index.html");

    // Standalone pages (pages/*.md -> /<name>.html)
    for (const auto &page : pages)
    {
        std::string updated;
        if (!page.date.empty())
            updated = "<p class=\"post-meta\">Updated <time datetime=\"" + html_escape(page.date) + "\">" +
                      format_date(page.date, "long") + "</time>" + (page.draft ? draft_badge : "") + "</p>";
        else if (page.draft)
            updated = "<p class=\"post-meta\">" + draft_badge + "</p>";
        // pdf: in the front matter puts a "Download PDF" link beside the title
        const std::string pdf = page.pdf.empty() ? "" : "<a class=\"page-pdf\" href=\"" + html_escape(page.pdf) + "\">Download PDF</a>";
        page_gen.generate_page("page.html",
                               {{"title", html_escape(page.title)},
                                {"slug", page.slug},
                                {"updated", updated},
                                {"pdf", pdf},
                                {"content", page.html}},
                               {page.title, page.description, page.url, page.slug},
                               output_dir + page.url);
    }

    page_gen.generate_page("404.html", {}, {"Page not found", "", "/404.html", ""}, output_dir + "/404.html");

    // RSS (published posts only, newest first)
    std::vector<RSSItem> rss_items;
    for (const auto &post : posts)
        if (!post.draft)
            rss_items.push_back({post.title, post.description, site.url + post.url, rfc822_date(post.date)});
    // lastBuildDate follows the newest post, so rebuilding unchanged content produces identical files.
    RSSGenerator::generate_rss({site.name, site.url + "/", blog_intro, site.url + "/rss.xml",
                                rss_items.empty() ? "" : rss_items.front().pub_date},
                               rss_items, output_dir + "/rss.xml");

    write_sitemap(site, posts, projects, pages, tags, output_dir + "/sitemap.xml");
    FileUtils::write_file(output_dir + "/robots.txt",
                          "User-agent: *\nAllow: /\n\nSitemap: " + site.url + "/sitemap.xml\n");

    auto count = [](size_t n, const char *word)
    { return std::to_string(n) + " " + word + (n == 1 ? "" : "s"); };
    std::cout << "Built " << count(posts.size(), "post") << ", " << count(projects.size(), "project") << ", "
              << count(pages.size(), "page") << ", " << count(tags.size(), "tag");
    if (drafts_skipped)
        std::cout << " (" << drafts_skipped << " draft" << (drafts_skipped == 1 ? "" : "s") << " skipped)";
    if (opt.drafts)
        std::cout << " [drafts included]";
    std::cout << " -> " << output_dir << std::endl;
    return errors ? 1 : 0;
}
