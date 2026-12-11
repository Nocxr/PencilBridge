#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <vector>

bool EncodeBitmapToPng(HBITMAP bitmap, std::vector<uint8_t>& png);
bool DecodePngToDibV5(const uint8_t* png, size_t pngSize, HGLOBAL& dibOut);
