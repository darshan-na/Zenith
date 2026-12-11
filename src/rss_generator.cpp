#include "includes/rss_generator.h"
#include "includes/file_utils.h"
#include <ctime>
#include <tinyxml2.h>

static std::string now_rfc822()
{
    std::time_t t = std::time(nullptr);
    std::tm tm{};
    gmtime_r(&t, &tm);
    char buf[64];
    std::strftime(buf, sizeof(buf), "%a, %d %b %Y %H:%M:%S GMT", &tm);
    return buf;
}

static void add_text(tinyxml2::XMLDocument &doc, tinyxml2::XMLElement *parent,
                     const char *name, const std::string &text)
{
    auto *el = doc.NewElement(name);
    el->SetText(text.c_str());
    parent->InsertEndChild(el);
}

void RSSGenerator::generate_rss(const RSSChannel &channel, const std::vector<RSSItem> &items,
                                const std::string &output_path)
{
    tinyxml2::XMLDocument doc;
    doc.InsertFirstChild(doc.NewDeclaration());

    auto *rss = doc.NewElement("rss");
    rss->SetAttribute("version", "2.0");
    rss->SetAttribute("xmlns:atom", "http://www.w3.org/2005/Atom");
    doc.InsertEndChild(rss);

    auto *ch = doc.NewElement("channel");
    rss->InsertEndChild(ch);
    add_text(doc, ch, "title", channel.title);
    add_text(doc, ch, "link", channel.link);
    add_text(doc, ch, "description", channel.description);
    add_text(doc, ch, "language", "en-us");
    add_text(doc, ch, "lastBuildDate", channel.last_build_date.empty() ? now_rfc822() : channel.last_build_date);
    add_text(doc, ch, "ttl", "60");

    auto *self = doc.NewElement("atom:link");
    self->SetAttribute("href", channel.feed_url.c_str());
    self->SetAttribute("rel", "self");
    self->SetAttribute("type", "application/rss+xml");
    ch->InsertEndChild(self);

    for (const auto &item : items)
    {
        auto *el = doc.NewElement("item");
        ch->InsertEndChild(el);
        add_text(doc, el, "title", item.title);
        add_text(doc, el, "link", item.link);
        add_text(doc, el, "description", item.description);
        if (!item.pub_date.empty())
            add_text(doc, el, "pubDate", item.pub_date);
        auto *guid = doc.NewElement("guid");
        guid->SetAttribute("isPermaLink", "true");
        guid->SetText(item.link.c_str());
        el->InsertEndChild(guid);
    }

    tinyxml2::XMLPrinter printer;
    doc.Print(&printer);
    FileUtils::write_file(output_path, printer.CStr());
}
