#!/usr/bin/env bash
set -euo pipefail
printf '%s\n' '#include <cstddef>' \
    'struct WebAsset { const char* path; const char* mime; const char* data; std::size_t size; };'
embed() {
    printf 'static constexpr char %s[] = R"PS4GalleryAsset(' "$1"
    cat "$2"
    printf ')PS4GalleryAsset";\n'
}
embed page web/index.html
embed style web/gallery.css
embed script web/gallery.js
cat <<'ASSETS'
static constexpr WebAsset web_assets[] = {
    {"/", "text/html; charset=utf-8", page, sizeof(page) - 1},
    {"/gallery.css", "text/css; charset=utf-8", style, sizeof(style) - 1},
    {"/gallery.js", "text/javascript; charset=utf-8", script, sizeof(script) - 1},
};
ASSETS
