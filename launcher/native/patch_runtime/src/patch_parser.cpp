#include "patch_parser.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>
#include <utility>

namespace sce {
namespace {

std::string trim(std::string value) {
    const auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char c) { return std::isspace(c) != 0; });
    const auto last = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char c) { return std::isspace(c) != 0; }).base();
    return first < last ? std::string(first, last) : std::string();
}

std::string lower_ascii(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::wstring widen_ascii(const std::string& value) {
    return std::wstring(value.begin(), value.end());
}

std::string narrow_ascii(const std::wstring& value) {
    std::string output;
    output.reserve(value.size());
    for (const wchar_t character : value)
        output.push_back(static_cast<char>(character));
    return output;
}

std::string strip_comment(const std::string& value) {
    std::size_t position = value.size();
    for (const std::string marker : {"//", "#", ";"}) {
        const std::size_t found = value.find(marker);
        if (found != std::string::npos)
            position = std::min(position, found);
    }
    return trim(value.substr(0, position));
}

std::string line_error(const std::string& source, std::size_t line, const std::string& message) {
    return source + ":" + std::to_string(line) + ": " + message;
}

bool is_hex(char value) {
    return std::isxdigit(static_cast<unsigned char>(value)) != 0;
}

bool parse_address(const std::string& text, PatchAddress& output, std::string& error) {
    const std::string value = trim(text);
    const std::size_t separator = value.rfind('+');
    if (separator == std::string::npos) {
        error = "address must be module.exe+HEX, module.dll+HEX or $exe+HEX";
        return false;
    }
    const std::string module = trim(value.substr(0, separator));
    std::string offset = trim(value.substr(separator + 1));
    const std::string lower_module = lower_ascii(module);
    const bool alias = lower_module == "$exe" || lower_module == "exe";
    const bool named_module = module.find_first_of("\\/\"") == std::string::npos &&
        (lower_module.size() > 4 && (lower_module.substr(lower_module.size() - 4) == ".exe" || lower_module.substr(lower_module.size() - 4) == ".dll"));
    if (!alias && !named_module) {
        error = "address module must be a bare .exe/.dll name or $exe";
        return false;
    }
    if (offset.size() > 2 && offset[0] == '0' && (offset[1] == 'x' || offset[1] == 'X'))
        offset.erase(0, 2);
    if (offset.empty() || !std::all_of(offset.begin(), offset.end(), is_hex)) {
        error = "module offset must be hexadecimal";
        return false;
    }
    try {
        std::size_t consumed = 0;
        const unsigned long long parsed = std::stoull(offset, &consumed, 16);
        if (consumed != offset.size()) {
            error = "invalid module offset";
            return false;
        }
        output = {widen_ascii(module), static_cast<std::uint64_t>(parsed)};
        return true;
    } catch (const std::exception&) {
        error = "module offset is outside the supported range";
        return false;
    }
}

int hex_digit(char value) {
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return 10 + value - 'a';
    if (value >= 'A' && value <= 'F') return 10 + value - 'A';
    return -1;
}

bool parse_bytes(std::string text, std::vector<std::uint8_t>& output, std::string& error) {
    std::replace(text.begin(), text.end(), ',', ' ');
    std::istringstream stream(text);
    std::string token;
    output.clear();
    while (stream >> token) {
        if (token.size() != 2 || hex_digit(token[0]) < 0 || hex_digit(token[1]) < 0) {
            error = "byte lists require two-digit hexadecimal values";
            return false;
        }
        output.push_back(static_cast<std::uint8_t>((hex_digit(token[0]) << 4) | hex_digit(token[1])));
        if (output.size() > kMaxWriteBytes) {
            error = "a write cannot exceed 4096 bytes";
            return false;
        }
    }
    if (output.empty()) {
        error = "byte list cannot be empty";
        return false;
    }
    return true;
}

std::string address_key(const PatchAddress& address) {
    return lower_ascii(narrow_ascii(address.module)) + "+" + std::to_string(address.offset);
}

bool validate_section_overlaps(const PatchSection& section, std::string& error) {
    std::vector<const PatchWrite*> ordered;
    for (const auto& write : section.writes)
        ordered.push_back(&write);
    std::sort(ordered.begin(), ordered.end(), [](const PatchWrite* left, const PatchWrite* right) {
        const std::string left_module = lower_ascii(narrow_ascii(left->address.module));
        const std::string right_module = lower_ascii(narrow_ascii(right->address.module));
        return left_module == right_module ? left->address.offset < right->address.offset : left_module < right_module;
    });
    for (std::size_t index = 1; index < ordered.size(); ++index) {
        const PatchWrite& left = *ordered[index - 1];
        const PatchWrite& right = *ordered[index];
        if (lower_ascii(narrow_ascii(left.address.module)) == lower_ascii(narrow_ascii(right.address.module)) &&
            left.address.offset + left.bytes.size() > right.address.offset) {
            error = "overlapping writes are not allowed";
            return false;
        }
    }
    return true;
}

bool validate_script(const PatchScript& script, std::string& error) {
    if (script.enable.writes.empty()) {
        error = "[ENABLE] must contain at least one write";
        return false;
    }
    if (!script.disable.assertions.empty()) {
        error = "assert is only allowed in [ENABLE]";
        return false;
    }
    std::map<std::string, const PatchWrite*> enable;
    std::map<std::string, const PatchWrite*> disable;
    std::map<std::string, const Assertion*> assertions;
    for (const auto& value : script.enable.writes) {
        if (!enable.emplace(address_key(value.address), &value).second) {
            error = "duplicate [ENABLE] write address";
            return false;
        }
    }
    for (const auto& value : script.disable.writes) {
        if (!disable.emplace(address_key(value.address), &value).second) {
            error = "duplicate [DISABLE] write address";
            return false;
        }
    }
    for (const auto& value : script.enable.assertions) {
        if (!assertions.emplace(address_key(value.address), &value).second) {
            error = "duplicate [ENABLE] assertion address";
            return false;
        }
    }
    if (enable.size() != disable.size() || enable.size() != assertions.size()) {
        error = "every [ENABLE] write requires one exact assert and one [DISABLE] write";
        return false;
    }
    for (const auto& pair : enable) {
        const auto assertion = assertions.find(pair.first);
        const auto restore = disable.find(pair.first);
        if (assertion == assertions.end() || restore == disable.end()) {
            error = "[ENABLE], assert and [DISABLE] addresses must match";
            return false;
        }
        if (pair.second->bytes.empty()) {
            error = "address label has no db bytes";
            return false;
        }
        if (assertion->second->expected.size() != pair.second->bytes.size()) {
            error = "assert and enabled write lengths differ";
            return false;
        }
        if (restore->second->bytes != assertion->second->expected) {
            error = "[DISABLE] bytes must match the asserted original bytes";
            return false;
        }
    }
    return validate_section_overlaps(script.enable, error) && validate_section_overlaps(script.disable, error);
}

} // namespace

ParseResult parse_patch_text(const std::string& input, const std::string& source) {
    ParseResult result;
    std::string text = input;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF)
        text.erase(0, 3);
    if (text.find('\0') != std::string::npos) {
        result.error = source + ": patch text contains a NUL byte";
        return result;
    }

    PatchSection* section = nullptr;
    PatchWrite* current = nullptr;
    std::istringstream stream(text);
    std::string original;
    std::size_t line_number = 0;
    while (std::getline(stream, original)) {
        ++line_number;
        if (!original.empty() && original.back() == '\r') original.pop_back();
        const std::string line = strip_comment(original);
        if (line.empty()) continue;
        const std::string lowered = lower_ascii(line);
        if (lowered == "[enable]" || lowered == "[disable]") {
            section = lowered == "[enable]" ? &result.script.enable : &result.script.disable;
            current = nullptr;
            continue;
        }
        if (!section) {
            result.error = line_error(source, line_number, "directives must be inside [ENABLE] or [DISABLE]");
            return result;
        }
        if (lowered.rfind("assert(", 0) == 0 && line.back() == ')') {
            const std::string inner = line.substr(line.find('(') + 1, line.size() - line.find('(') - 2);
            const std::size_t comma = inner.find(',');
            if (comma == std::string::npos) {
                result.error = line_error(source, line_number, "assert requires an address and expected bytes");
                return result;
            }
            Assertion assertion;
            assertion.line = line_number;
            std::string detail;
            if (!parse_address(inner.substr(0, comma), assertion.address, detail) || !parse_bytes(inner.substr(comma + 1), assertion.expected, detail)) {
                result.error = line_error(source, line_number, detail);
                return result;
            }
            section->assertions.push_back(std::move(assertion));
            current = nullptr;
            continue;
        }
        if (line.back() == ':') {
            PatchWrite write;
            write.line = line_number;
            std::string detail;
            if (!parse_address(line.substr(0, line.size() - 1), write.address, detail)) {
                result.error = line_error(source, line_number, detail);
                return result;
            }
            section->writes.push_back(std::move(write));
            current = &section->writes.back();
            continue;
        }
        if (lowered == "db" || lowered.rfind("db ", 0) == 0 || lowered.rfind("db\t", 0) == 0) {
            if (!current) {
                result.error = line_error(source, line_number, "db requires a preceding module+offset label");
                return result;
            }
            std::vector<std::uint8_t> bytes;
            std::string detail;
            if (!parse_bytes(line.substr(2), bytes, detail) || current->bytes.size() + bytes.size() > kMaxWriteBytes) {
                result.error = line_error(source, line_number, detail.empty() ? "a write cannot exceed 4096 bytes" : detail);
                return result;
            }
            current->bytes.insert(current->bytes.end(), bytes.begin(), bytes.end());
            continue;
        }
        result.error = line_error(source, line_number, "unsupported directive; only assert, address labels and db are allowed");
        return result;
    }
    if (!validate_script(result.script, result.error)) {
        result.error = source + ": " + result.error;
        return result;
    }
    result.ok = true;
    return result;
}

ParseResult parse_patch_file(const std::filesystem::path& path) {
    std::error_code ec;
    const std::uintmax_t size = std::filesystem::file_size(path, ec);
    if (ec)
        return {false, {}, "could not read patch file size: " + path.string()};
    if (size > kMaxPatchFileBytes)
        return {false, {}, "patch file exceeds 1 MiB: " + path.string()};
    std::ifstream stream(path, std::ios::binary);
    if (!stream)
        return {false, {}, "could not open patch file: " + path.string()};
    std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    return parse_patch_text(text, path.string());
}

} // namespace sce
