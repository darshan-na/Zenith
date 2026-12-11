#pragma once
#include <string>
#include <map>
#include <vector>

class MarkdownParser {
public:
    // Markdown -> HTML. Supports GitHub-flavoured markdown (tables, strikethrough, autolinks,
    // task lists, footnotes) plus GitHub-style callouts:
    //
    //   > [!NOTE]            > [!WARNING] Custom title
    //   > Body text.         > Body text.
    //
    // Callout types: NOTE, TIP, IMPORTANT, WARNING, CAUTION (aliases: INFO, HINT, DANGER).
    static std::string parse_markdown(const std::string& markdown);

    // Strips the front matter block (between the leading '---' lines) from `markdown`
    // and returns its key/value pairs. `source` is only used in warning messages.
    static std::map<std::string, std::string> extract_front_matter(std::string& markdown,
                                                                   const std::string& source = "");
};
