#include "includes/page_generator.h"
#include "includes/file_utils.h"
#include "includes/utils.h"
#include <algorithm>
#include <cctype>
#include <iostream>

PageGenerator::PageGenerator(const std::string &template_dir, const SiteInfo &site)
    : template_dir_(template_dir), site_(site) {}

const std::string &PageGenerator::load_template(const std::string &template_name)
{
    auto it = template_cache_.find(template_name);
    if (it == template_cache_.end())
    {
        std::string content = FileUtils::read_file(template_dir_ + "/" + template_name);
        if (content.empty())
            std::cerr << "warning: template " << template_dir_ << "/" << template_name << " is missing or empty\n";
        it = template_cache_.emplace(template_name, std::move(content)).first;
    }
    return it->second;
}

// Replace {{key}} placeholders in a single pass. Inserted values are never re-scanned, so
// content that happens to contain "{{title}}" (e.g. a code sample) is left untouched.
std::string PageGenerator::render(const std::string &tpl,
                                  const std::map<std::string, std::string> &data,
                                  const std::string &template_name)
{
    std::string out;
    out.reserve(tpl.size() * 2);
    size_t pos = 0;
    while (true)
    {
        size_t open = tpl.find("{{", pos);
        if (open == std::string::npos)
            break;
        size_t close = tpl.find("}}", open + 2);
        if (close == std::string::npos)
            break;
        std::string key = trim(tpl.substr(open + 2, close - open - 2));
        bool is_key = !key.empty() && std::all_of(key.begin(), key.end(), [](unsigned char c)
                                                  { return std::islower(c) || c == '_'; });
        out.append(tpl, pos, open - pos);
        if (!is_key)
        {
            out.append(tpl, open, close + 2 - open);
        }
        else if (auto it = data.find(key); it != data.end())
        {
            out += it->second;
        }
        else if (warned_.insert(template_name + ":" + key).second)
        {
            std::cerr << "warning: " << template_name << " uses {{" << key << "}} but no value was provided\n";
        }
        pos = close + 2;
    }
    out.append(tpl, pos, std::string::npos);
    return out;
}

void PageGenerator::generate_page(const std::string &template_name,
                                  const std::map<std::string, std::string> &data,
                                  const PageMeta &meta,
                                  const std::string &output_path)
{
    std::map<std::string, std::string> page_data = data;
    page_data["site_name"] = html_escape(site_.name);
    std::string content = render(load_template(template_name), page_data, template_name);

    const std::string description = meta.description.empty() ? site_.description : meta.description;
    std::map<std::string, std::string> base = {
        {"content", content},
        {"page_title", html_escape(meta.title.empty() ? site_.name : meta.title + " · " + site_.name)},
        {"og_title", html_escape(meta.title.empty() ? site_.name : meta.title)},
        {"description", html_escape(description)},
        {"canonical", site_.url + meta.path},
        {"og_type", meta.og_type},
        {"section", meta.section},
        {"site_name", html_escape(site_.name)},
        {"author", html_escape(site_.author)},
        {"year", std::to_string(site_.year)},
        {"asset_version", site_.asset_version},
        {"header_links", site_.header_links},
        {"footer_links", site_.footer_links},
    };
    std::string html = render(load_template("base.html"), base, "base.html");

    // Mark the nav link for the current section so it can be styled (and announced) as current.
    if (!meta.section.empty())
    {
        const std::string marker = "data-nav=\"" + meta.section + "\"";
        for (size_t pos = html.find(marker); pos != std::string::npos; pos = html.find(marker, pos))
        {
            pos += marker.size();
            html.insert(pos, " aria-current=\"page\"");
        }
    }
    FileUtils::write_file(output_path, html);
}

// Blog posts, newest first. Optionally grouped under year headings.
std::string PageGenerator::generate_post_list(const std::vector<const Entry *> &posts,
                                              bool group_by_year, bool show_description) const
{
    if (posts.empty())
        return "<p class=\"empty\">Nothing here yet.</p>";

    std::string html;
    std::string current_year = "\x01";
    auto open_list = [&]
    { html += "<ol class=\"entries\">\n"; };

    if (!group_by_year)
        open_list();
    for (const Entry *post : posts)
    {
        if (group_by_year)
        {
            std::string year = date_year(post->date);
            if (year != current_year)
            {
                if (current_year != "\x01")
                    html += "</ol>\n</section>\n";
                html += "<section class=\"archive\">\n<h2 class=\"archive-year\">" +
                        (year.empty() ? std::string("Undated") : year) + "</h2>\n";
                open_list();
                current_year = year;
            }
        }
        std::string date = format_date(post->date, group_by_year ? "short" : "long");
        html += "<li class=\"entry\">\n<div class=\"entry-head\">"
                "<a class=\"entry-title\" href=\"" + post->url + "\">" + html_escape(post->title) + "</a>" +
                (post->draft ? "<span class=\"draft-badge\">Draft</span>" : "") +
                "<time class=\"entry-date\" datetime=\"" + html_escape(post->date) + "\">" + date + "</time></div>\n";
        if (show_description && !post->description.empty())
            html += "<p class=\"entry-desc\">" + html_escape(post->description) + "</p>\n";
        html += "</li>\n";
    }
    html += "</ol>\n";
    if (group_by_year)
        html += "</section>\n";
    return html;
}

std::string PageGenerator::generate_project_list(const std::vector<const Entry *> &projects) const
{
    if (projects.empty())
        return "<p class=\"empty\">Nothing here yet.</p>";

    std::string html = "<ol class=\"entries\">\n";
    for (const Entry *project : projects)
    {
        html += "<li class=\"entry\">\n<div class=\"entry-head\">"
                "<a class=\"entry-title\" href=\"" + project->url + "\">" + html_escape(project->title) + "</a>" +
                (project->draft ? "<span class=\"draft-badge\">Draft</span>" : "") +
                "<time class=\"entry-date\" datetime=\"" + html_escape(project->date) + "\">" +
                format_date(project->date, "year") + "</time></div>\n";
        if (!project->description.empty())
            html += "<p class=\"entry-desc\">" + html_escape(project->description) + "</p>\n";
        if (!project->technologies.empty())
        {
            std::string tech;
            for (const auto &t : project->technologies)
                tech += (tech.empty() ? "" : "<span class=\"sep\">·</span>") + html_escape(t);
            html += "<p class=\"entry-meta\">" + tech + "</p>\n";
        }
        html += "</li>\n";
    }
    return html + "</ol>\n";
}

// "Topics" row on the blog index: every tag, alphabetical.
std::string PageGenerator::generate_tag_list(const std::vector<std::string> &tags) const
{
    std::string html = "<nav class=\"topics\" aria-label=\"Topics\">\n";
    for (const auto &tag : tags)
        html += "<a href=\"/blogs/tag/" + FileUtils::slugify(tag) + ".html\">" + html_escape(tag) + "</a>\n";
    return html + "</nav>";
}

// Inline, comma-separated tag links (used at the end of a post).
std::string PageGenerator::generate_tag_links(const std::vector<std::string> &tags) const
{
    std::string html;
    for (size_t i = 0; i < tags.size(); ++i)
    {
        if (i)
            html += ", ";
        html += "<a href=\"/blogs/tag/" + FileUtils::slugify(tags[i]) + ".html\">" + html_escape(tags[i]) + "</a>";
    }
    return html;
}

std::string PageGenerator::generate_post_nav(const Entry *older, const Entry *newer) const
{
    if (!older && !newer)
        return "";
    std::string html = "<nav class=\"post-nav\" aria-label=\"More posts\">\n";
    if (older)
        html += "<a class=\"post-nav-link prev\" href=\"" + older->url + "\" rel=\"prev\">"
                "<span class=\"post-nav-label\">← Older</span><span class=\"post-nav-title\">" +
                html_escape(older->title) + "</span></a>\n";
    else
        html += "<span></span>\n";
    if (newer)
        html += "<a class=\"post-nav-link next\" href=\"" + newer->url + "\" rel=\"next\">"
                "<span class=\"post-nav-label\">Newer →</span><span class=\"post-nav-title\">" +
                html_escape(newer->title) + "</span></a>\n";
    return html + "</nav>";
}
