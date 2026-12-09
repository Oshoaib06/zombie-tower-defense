#pragma once

#include <string>

// Where the game's data files are. A build run on the machine that made it reads
// the source tree (so shader edits apply without rebuilding); a copied or moved
// build reads the "assets" folder next to the executable.
const std::string& assetDir();    // ends with a slash
const std::string& uiFontPath();  // Roboto, bundled with Dear ImGui
