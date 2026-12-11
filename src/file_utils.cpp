#include "includes/file_utils.h"
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <cctype>
#include <iostream>

namespace fs = std::filesystem;

// Read the contents of a file
std::string FileUtils::read_file(const std::string& path) {
    std::ifstream file(path);
    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    file.close();
    return content;
}

// Write the contents to a file, creating parent directories as needed
void FileUtils::write_file(const std::string& path, const std::string& content) {
    fs::path p(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path());
    std::ofstream file(path, std::ios::binary);
    file << content;
}

// Copy a directory (recursively). A missing source is reported, not fatal.
void FileUtils::copy_directory(const std::string& src, const std::string& dst) {
    if (!fs::is_directory(src)) {
        std::cerr << "warning: directory " << src << " not found, skipping copy\n";
        return;
    }
    fs::create_directories(dst);
    for (const auto& entry : fs::recursive_directory_iterator(src)) {
        const auto name = entry.path().filename().string();
        if (name == ".DS_Store") continue;
        const auto target = fs::path(dst) / fs::relative(entry.path(), src);
        if (entry.is_directory()) fs::create_directories(target);
        else fs::copy_file(entry.path(), target, fs::copy_options::overwrite_existing);
    }
}

// Slugify a string 
// A slug is URL friendly version of a string
// It converts the string to lowercase, replaces spaces with hyphens, and removes invalid characters(only alphanumeric characters are allowed)
std::string FileUtils::slugify(const std::string& text) {
    std::string slug = text;
    std::transform(slug.begin(), slug.end(), slug.begin(), [](unsigned char c) { return std::tolower(c); });
    std::replace(slug.begin(), slug.end(), ' ', '-');
    slug.erase(std::remove_if(slug.begin(), slug.end(), [](unsigned char c) { 
        return !std::isalnum(c) && c != '-'; 
    }), slug.end());
    return slug;
}