#include "mm6r/app/typed_text.h"

namespace mm6r::app {

std::string withTyped(std::string name, std::string_view text, std::size_t longest) {
    for (std::size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i]);
        unsigned code = lead;
        std::size_t length = 1;
        if (lead >= 0xC0 && lead < 0xE0 && i + 1 < text.size()) {
            code = ((lead & 0x1FU) << 6U) | (static_cast<unsigned char>(text[i + 1]) & 0x3FU);
            length = 2;
        } else if (lead >= 0xE0) {
            code = 0x100; // beyond the font
            length = lead >= 0xF0 ? 4 : 3;
        }
        if (code >= 0x20 && code < 0x100 && code != 0x7F && name.size() < longest) {
            name += static_cast<char>(code);
        }
        i += length;
    }
    return name;
}

} // namespace mm6r::app
