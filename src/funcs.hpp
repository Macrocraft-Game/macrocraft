#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Reads a whole file, returns an empty vector if it can't be opened.
std::vector<uint8_t> read_file_bytes(const std::string& path);
