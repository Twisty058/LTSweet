#ifndef EXPR_EVAL_H
#define EXPR_EVAL_H

#include <string>
#include <vector>
#include <map>
#include <cctype>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include "simulator.h"
#include "component.h"

namespace ExprEval
{
    inline std::string toLower(const std::string& s)
    {
        std::string r;
        r.reserve(s.size());
        for (char c : s) r.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        return r;
    }

    inline std::string trim(const std::string& s)
    {
        size_t a = 0;
        while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
        size_t b = s.size();
        while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
        return s.substr(a, b - a);
    }

    inline int resolveNodeId(const std::string& rawName,
                             const std::map<int, std::string>& customNames,
                             int maxNodes)
    {
        std::string key = toLower(trim(rawName));
        if (key.empty()) return -1;
        if (key == "0" || key == "gnd") return 0;

        // 1. Match custom node name (case-insensitive)
        for (const auto& kv : customNames)
        {
            if (toLower(kv.second) == key) return kv.first;
        }

        // 2. Match "N<id>" or "n<id>"
        if (key[0] == 'n' && key.size() > 1)
        {
            bool allDigits = true;
            for (size_t i = 1; i < key.size(); ++i)
                if (!std::isdigit(static_cast<unsigned char>(key[i]))) { allDigits = false; break; }
            if (allDigits)
            {
                int id = std::atoi(key.c_str() + 1);
                if (id >= 0 && id <= maxNodes) return id;
            }
        }

        // 3. Match bare integer node id
        bool allDigits = true;
        for (char c : key)
            if (!std::isdigit(static_cast<unsigned char>(c))) { allDigits = false; break; }
        if (allDigits)
        {
            int id = std::atoi(key.c_str());
            if (id >= 0 && id <= maxNodes) return id;
        }

        return -1;
    }

    class Parser
    {
    public:
        Parser(const std::string& expr,
               const SimulationResult& sim,
               const std::map<int, std::string>& customNames,
               size_t sampleIdx)
            : s(expr), pos(0), sim(sim), customNames(customNames), idx(sampleIdx) {}

        bool parse(double& outVal, std::string& outErr)
        {
            err.clear();
            outVal = parseExpr();
            skipWs();
            if (err.empty() && pos < s.size())
            {
                err = std::string("Unexpected character '") + s[pos] + "'";
            }
            if (!err.empty()) { outErr = err; return false; }
            return true;
        }

    private:
        const std::string& s;
        size_t pos;
        const SimulationResult& sim;
        const std::map<int, std::string>& customNames;
        size_t idx;
        std::string err;

        void skipWs()
        {
            while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) ++pos;
        }

        double parseExpr()
        {
            double val = parseTerm();
            while (err.empty())
            {
                skipWs();
                if (pos < s.size() && s[pos] == '+')
                {
                    ++pos;
                    val += parseTerm();
                }
                else if (pos < s.size() && s[pos] == '-')
                {
                    ++pos;
                    val -= parseTerm();
                }
                else break;
            }
            return val;
        }

        double parseTerm()
        {
            double val = parseFactor();
            while (err.empty())
            {
                skipWs();
                if (pos < s.size() && s[pos] == '*')
                {
                    ++pos;
                    val *= parseFactor();
                }
                else if (pos < s.size() && s[pos] == '/')
                {
                    ++pos;
                    double denom = parseFactor();
                    if (std::abs(denom) < 1e-30) val = 0.0;
                    else val /= denom;
                }
                else break;
            }
            return val;
        }

        double parseFactor()
        {
            skipWs();
            if (pos >= s.size())
            {
                err = "Unexpected end of expression";
                return 0.0;
            }

            if (s[pos] == '+') { ++pos; return parseFactor(); }
            if (s[pos] == '-') { ++pos; return -parseFactor(); }

            if (s[pos] == '(')
            {
                ++pos;
                double val = parseExpr();
                skipWs();
                if (pos >= s.size() || s[pos] != ')')
                {
                    err = "Missing closing ')'";
                    return 0.0;
                }
                ++pos;
                return val;
            }

            // Number (with optional SI suffix)
            if (std::isdigit(static_cast<unsigned char>(s[pos])) || s[pos] == '.')
            {
                size_t start = pos;
                while (pos < s.size() && (std::isalnum(static_cast<unsigned char>(s[pos])) || s[pos] == '.'))
                {
                    // stop before e+ / e- handled carefully
                    if ((s[pos] == 'e' || s[pos] == 'E') && pos + 1 < s.size() && (s[pos + 1] == '+' || s[pos + 1] == '-'))
                        pos += 2;
                    else
                        ++pos;
                }
                std::string tok = s.substr(start, pos - start);
                double num = 0.0;
                if (!parseEngineering(tok, num))
                {
                    err = "Invalid number: " + tok;
                    return 0.0;
                }
                return num;
            }

            // Identifier: V(name), I(name), Vn2, etc.
            if (std::isalpha(static_cast<unsigned char>(s[pos])) || s[pos] == '_')
            {
                size_t start = pos;
                while (pos < s.size() && (std::isalnum(static_cast<unsigned char>(s[pos])) || s[pos] == '_'))
                    ++pos;
                std::string ident = s.substr(start, pos - start);
                std::string low = toLower(ident);

                skipWs();
                if (pos < s.size() && s[pos] == '(')
                {
                    ++pos;
                    size_t argStart = pos;
                    while (pos < s.size() && s[pos] != ')') ++pos;
                    if (pos >= s.size())
                    {
                        err = "Missing ')' after " + ident + "(";
                        return 0.0;
                    }
                    std::string arg = trim(s.substr(argStart, pos - argStart));
                    ++pos; // consume ')'

                    if (low == "v")
                    {
                        return lookupVoltage(arg);
                    }
                    if (low == "i")
                    {
                        return lookupCurrent(arg);
                    }
                    if (low == "abs")
                    {
                        Parser sub(arg, sim, customNames, idx);
                        double subVal = 0.0;
                        if (!sub.parse(subVal, err)) return 0.0;
                        return std::abs(subVal);
                    }
                    err = "Unknown function: " + ident;
                    return 0.0;
                }

                // Shorthand like Vn2 / vn1 / Vout
                if (low.size() >= 2 && low[0] == 'v')
                {
                    std::string nodePart = ident.substr(1);
                    if (resolveNodeId(nodePart, customNames, sim.numNodes) >= 0)
                        return lookupVoltage(nodePart);
                }

                // Direct custom node name or N<id>
                int nid = resolveNodeId(ident, customNames, sim.numNodes);
                if (nid >= 0)
                {
                    if (nid == 0) return 0.0;
                    auto it = sim.nodeWaveforms.find(nid);
                    if (it != sim.nodeWaveforms.end() && idx < it->second.size())
                        return it->second[idx];
                }

                err = "Unknown symbol: " + ident;
                return 0.0;
            }

            err = std::string("Unexpected character '") + s[pos] + "'";
            return 0.0;
        }

        double lookupVoltage(const std::string& arg)
        {
            int nid = resolveNodeId(arg, customNames, sim.numNodes);
            if (nid < 0)
            {
                err = "Unknown node: " + arg;
                return 0.0;
            }
            if (nid == 0) return 0.0;
            auto it = sim.nodeWaveforms.find(nid);
            if (it == sim.nodeWaveforms.end() || idx >= it->second.size())
            {
                err = "No waveform for node: " + arg;
                return 0.0;
            }
            return it->second[idx];
        }

        double lookupCurrent(const std::string& arg)
        {
            std::string target = toLower(trim(arg));
            for (const auto& kv : sim.currentWaveforms)
            {
                if (toLower(kv.first) == target)
                {
                    if (idx < kv.second.size()) return kv.second[idx];
                    return 0.0;
                }
            }
            err = "Unknown component current: " + arg;
            return 0.0;
        }
    };

    inline bool evaluateTrace(const std::string& expr,
                              const SimulationResult& sim,
                              const std::map<int, std::string>& customNames,
                              std::vector<double>& outValues,
                              std::string& outError)
    {
        outValues.clear();
        if (sim.time.empty())
        {
            outError = "No transient data available.";
            return false;
        }
        outValues.reserve(sim.time.size());
        for (size_t i = 0; i < sim.time.size(); ++i)
        {
            Parser p(expr, sim, customNames, i);
            double v = 0.0;
            if (!p.parse(v, outError))
            {
                outValues.clear();
                return false;
            }
            outValues.push_back(v);
        }
        return true;
    }
}

#endif // EXPR_EVAL_H
