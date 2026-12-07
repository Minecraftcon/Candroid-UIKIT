#pragma once

#include "icons.hpp"

#include <string>
#include <string_view>
#include <unordered_map>

#if defined(__has_include)
  #if __has_include("cui_iconify_registry.hpp")
    #include "cui_iconify_registry.hpp"
    #define CUI_INTERNAL_HAS_ICONIFY_REGISTRY 1
  #endif
#endif

namespace cui::compose {

#ifndef CUI_INTERNAL_HAS_ICONIFY_REGISTRY
namespace detail {
inline std::string_view lookup_iconify_svg(std::string_view) { return {}; }
} // namespace detail
#endif

// Look up any Iconify icon ("prefix:name", e.g. "lucide:camera", "material-symbols:mic")
// auto-fetched at build time by CuiIconify.cmake (zero runtime network calls).
inline const VectorIcon& iconify(std::string_view name) {
    static std::unordered_map<std::string, VectorIcon> cache;
    std::string key(name);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;

    std::string_view svg = detail::lookup_iconify_svg(name);
    VectorIcon parsed = svg.empty() ? VectorIcon{} : parse_svg(svg);
    auto [ins, _] = cache.emplace(std::move(key), std::move(parsed));
    return ins->second;
}

} // namespace cui::compose

#define CUI_ICON(name) (::cui::compose::iconify(name))
