#pragma once

#include <map>
#include <optional>
#include <string>

// Just enough HTTP for the tablet page and its commands.
struct HttpRequest
{
    std::string method, path, body;
    std::map<std::string, std::string> headers; // names in lower case
};

enum class HttpParse { incomplete, ok, bad };

constexpr size_t maxHttpHeader = 8192, maxHttpBody = 4096;

// Takes one request off the front of `buffer`, once all of it has arrived.
inline HttpParse parseHttp (std::string& buffer, HttpRequest& request)
{
    const auto end = buffer.find ("\r\n\r\n");

    if (end == std::string::npos)
        return buffer.size() > maxHttpHeader ? HttpParse::bad : HttpParse::incomplete;

    if (end > maxHttpHeader)
        return HttpParse::bad;

    const auto head = buffer.substr (0, end + 2);
    const auto lineEnd = head.find ("\r\n");
    const auto first = head.substr (0, lineEnd);
    const auto space = first.find (' ');
    const auto second = space == std::string::npos ? space : first.find (' ', space + 1);

    if (second == std::string::npos)
        return HttpParse::bad;

    HttpRequest parsed;
    parsed.method = first.substr (0, space);
    parsed.path = first.substr (space + 1, second - space - 1);

    for (auto at = lineEnd + 2; at < head.size();)
    {
        const auto next = head.find ("\r\n", at);
        const auto line = head.substr (at, next - at);
        const auto colon = line.find (':');

        if (colon != std::string::npos)
        {
            auto name = line.substr (0, colon);

            for (auto& c : name)
                c = (char) (c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);

            const auto start = line.find_first_not_of (' ', colon + 1);
            parsed.headers[name] = start == std::string::npos ? "" : line.substr (start);
        }

        at = next + 2;
    }

    size_t length = 0;

    if (const auto found = parsed.headers.find ("content-length"); found != parsed.headers.end())
    {
        if (found->second.empty() || found->second.size() > 5
            || found->second.find_first_not_of ("0123456789") != std::string::npos)
            return HttpParse::bad;

        length = (size_t) std::stoul (found->second);
    }

    if (length > maxHttpBody)
        return HttpParse::bad;

    if (buffer.size() < end + 4 + length)
        return HttpParse::incomplete;

    parsed.body = buffer.substr (end + 4, length);
    buffer.erase (0, end + 4 + length);
    request = std::move (parsed);
    return HttpParse::ok;
}

inline std::string httpResponse (const std::string& status, const std::string& type, const std::string& body)
{
    return "HTTP/1.1 " + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string (body.size())
           + "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n\r\n" + body;
}
