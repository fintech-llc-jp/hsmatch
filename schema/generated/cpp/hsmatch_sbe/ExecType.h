/* Generated SBE (Simple Binary Encoding) message codec */
#ifndef _HSMATCH_SBE_EXECTYPE_CXX_H_
#define _HSMATCH_SBE_EXECTYPE_CXX_H_

#if !defined(__STDC_LIMIT_MACROS)
#  define __STDC_LIMIT_MACROS 1
#endif

#include <cstdint>
#include <iomanip>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <sstream>
#include <string>

#define SBE_NULLVALUE_INT8 (std::numeric_limits<std::int8_t>::min)()
#define SBE_NULLVALUE_INT16 (std::numeric_limits<std::int16_t>::min)()
#define SBE_NULLVALUE_INT32 (std::numeric_limits<std::int32_t>::min)()
#define SBE_NULLVALUE_INT64 (std::numeric_limits<std::int64_t>::min)()
#define SBE_NULLVALUE_UINT8 (std::numeric_limits<std::uint8_t>::max)()
#define SBE_NULLVALUE_UINT16 (std::numeric_limits<std::uint16_t>::max)()
#define SBE_NULLVALUE_UINT32 (std::numeric_limits<std::uint32_t>::max)()
#define SBE_NULLVALUE_UINT64 (std::numeric_limits<std::uint64_t>::max)()

namespace hsmatch {
namespace sbe {

class ExecType
{
public:
    enum Value
    {
        New = static_cast<std::uint8_t>(1),
        Trade = static_cast<std::uint8_t>(2),
        Cancelled = static_cast<std::uint8_t>(3),
        Replaced = static_cast<std::uint8_t>(4),
        Rejected = static_cast<std::uint8_t>(5),
        NULL_VALUE = static_cast<std::uint8_t>(255)
    };

    static ExecType::Value get(const std::uint8_t value)
    {
        switch (value)
        {
            case static_cast<std::uint8_t>(1): return New;
            case static_cast<std::uint8_t>(2): return Trade;
            case static_cast<std::uint8_t>(3): return Cancelled;
            case static_cast<std::uint8_t>(4): return Replaced;
            case static_cast<std::uint8_t>(5): return Rejected;
            case static_cast<std::uint8_t>(255): return NULL_VALUE;
        }

        throw std::runtime_error("unknown value for enum ExecType [E103]");
    }

    static const char *c_str(const ExecType::Value value)
    {
        switch (value)
        {
            case New: return "New";
            case Trade: return "Trade";
            case Cancelled: return "Cancelled";
            case Replaced: return "Replaced";
            case Rejected: return "Rejected";
            case NULL_VALUE: return "NULL_VALUE";
        }

        throw std::runtime_error("unknown value for enum ExecType [E103]:");
    }

    template<typename CharT, typename Traits>
    friend std::basic_ostream<CharT, Traits> & operator << (
        std::basic_ostream<CharT, Traits> &os, ExecType::Value m)
    {
        return os << ExecType::c_str(m);
    }
};

}
}

#endif
