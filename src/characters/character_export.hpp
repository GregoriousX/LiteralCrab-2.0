// SPDX-License-Identifier: GPL-3.0-only
// [Character] ExportAssets: writes the source character's own files into the mod folder once, laid
// out and named the way AssetDirectory expects them, so an author can edit and use them.
#pragma once
#include "characters/figure_registry.hpp"
#include "characters/native_catalog.hpp"

namespace crabe::di2 {
struct ExportSource {
    std::string model;            // Entity path of the source, e.g. "characters/ts_zurg/ts_zurg".
    std::string mesh;             // Mesh path without extension; may live in another folder.
    const data::Table* dna{};
    std::string treeFile;         // Shipped skill tree the character starts from.
    std::vector<std::string> toolFiles;
};
// Writes <mod>/exported. An existing folder is never touched. Failures only leave a message.
void exportCharacterFiles(NativeCatalog& catalog, const CustomFigure& figure, const ExportSource& source,
    std::vector<std::string>& messages);
// Texture keys (16 hex digits) a material bundle names, in order.
std::vector<std::string> bundleTextures(std::string_view bundle);
}
