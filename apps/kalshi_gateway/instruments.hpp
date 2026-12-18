#pragma once

// Our InstrumentId -> Kalshi market ticker.
//
// Loaded once at startup from a CSV file with one "id,ticker" per line, e.g.
//   1,KXFEDDECISION-26DEC-H0
// Blank lines and lines starting with '#' are skipped.

#include <moocow/messages.hpp>

#include <charconv>
#include <fstream>
#include <istream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>

namespace Moocow::Kalshi
{

class InstrumentMap
{
  public:
    static InstrumentMap fromCsv(std::istream &in)
    {
        InstrumentMap map;
        std::string line;
        int lineNo = 0;
        while (std::getline(in, line))
        {
            ++lineNo;
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.empty() || line[0] == '#')
                continue;
            const auto comma = line.find(',');
            InstrumentId id{};
            auto [ptr, ec] = std::from_chars(line.data(), line.data() + comma, id);
            if (comma == std::string::npos || ec != std::errc{} || ptr != line.data() + comma ||
                comma + 1 >= line.size())
                throw std::runtime_error("instruments: bad line " + std::to_string(lineNo) + ": " +
                                         line);
            map.m_tickers[id] = line.substr(comma + 1);
        }
        return map;
    }

    static InstrumentMap fromFile(const std::string &path)
    {
        std::ifstream in(path);
        if (!in)
            throw std::runtime_error("instruments: cannot open " + path);
        return fromCsv(in);
    }

    void add(InstrumentId id, std::string ticker) { m_tickers[id] = std::move(ticker); }

    std::optional<std::string_view> ticker(InstrumentId id) const
    {
        auto it = m_tickers.find(id);
        if (it == m_tickers.end())
            return std::nullopt;
        return std::string_view(it->second);
    }

    std::size_t size() const { return m_tickers.size(); }

  private:
    std::unordered_map<InstrumentId, std::string> m_tickers;
};

} // namespace Moocow::Kalshi
