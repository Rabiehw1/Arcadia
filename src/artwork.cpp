// SPDX-License-Identifier: GPL-2.0-or-later
#include "artwork.h"
#include <SDL_opengl.h>
#include <algorithm>
#include <cstdlib>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#include <wincodec.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
#endif

void Artwork::clear()
{
	if (texture) glDeleteTextures(1, &texture);
	texture = 0;
}

// A line counts as border when nearly all of it is see-through or dark:
// black, or the dark grey some games letterbox with. 2% noise is allowed.
static bool borderLine(const unsigned char* rgba, int width, int x, int y, int dx, int dy, int count)
{
	int bright = 0;
	for (int i = 0; i < count; i++) {
		const unsigned char* p = rgba + (size_t(y + dy * i) * width + (x + dx * i)) * 4;
		if (p[3] > 24 && std::max({ p[0], p[1], p[2] }) > 48)
			bright++;
	}
	return bright * 50 <= count;
}

void trimBorders(const unsigned char* rgba, int width, int height, int& x0, int& y0, int& x1, int& y1)
{
	x0 = y0 = 0;
	x1 = width;
	y1 = height;
	const int maxX = width / 5, maxY = height / 5;
	while (y0 < maxY && borderLine(rgba, width, 0, y0, 1, 0, width)) y0++;
	while (height - y1 < maxY && borderLine(rgba, width, 0, y1 - 1, 1, 0, width)) y1--;
	while (x0 < maxX && borderLine(rgba, width, x0, y0, 0, 1, y1 - y0)) x0++;
	while (width - x1 < maxX && borderLine(rgba, width, x1 - 1, y0, 0, 1, y1 - y0)) x1--;
	// A thin trim is likely part of the art, not a border.
	if (x0 + (width - x1) < width / 50) x0 = 0, x1 = width;
	if (y0 + (height - y1) < height / 50) y0 = 0, y1 = height;
}

void Artwork::load(const fs::path& file, int maxDimension)
{
	clear();
#ifdef _WIN32
	if (file.empty()) return;
	HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
	{
		ComPtr<IWICImagingFactory> factory;
		ComPtr<IWICBitmapDecoder> decoder;
		ComPtr<IWICBitmapFrameDecode> frame;
		ComPtr<IWICBitmapScaler> scaler;
		ComPtr<IWICFormatConverter> rgba;
		UINT w = 0, h = 0;
		if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
				IID_PPV_ARGS(factory.GetAddressOf()))) &&
			SUCCEEDED(factory->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ,
				WICDecodeMetadataCacheOnDemand, &decoder)) &&
			SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&w, &h)) && w && h) {
			double scale = std::min(1., double(maxDimension) / std::max(w, h));
			width = std::max(1, int(w * scale));
			height = std::max(1, int(h * scale));
			std::vector<BYTE> pixels(width * height * 4);
			if (SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
				SUCCEEDED(scaler->Initialize(frame.Get(), width, height, WICBitmapInterpolationModeFant)) &&
				SUCCEEDED(factory->CreateFormatConverter(&rgba)) &&
				SUCCEEDED(rgba->Initialize(scaler.Get(), GUID_WICPixelFormat32bppRGBA,
					WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
				SUCCEEDED(rgba->CopyPixels(nullptr, width * 4, (UINT)pixels.size(), pixels.data()))) {
				int x0, y0, x1, y1;
				trimBorders(pixels.data(), width, height, x0, y0, x1, y1);
				if (x0 || y0 || x1 != width || y1 != height) {
					std::vector<BYTE> inner(size_t(x1 - x0) * (y1 - y0) * 4);
					for (int y = y0; y < y1; y++)
						std::copy_n(&pixels[(size_t(y) * width + x0) * 4], size_t(x1 - x0) * 4,
							&inner[size_t(y - y0) * (x1 - x0) * 4]);
					pixels.swap(inner);
					width = x1 - x0;
					height = y1 - y0;
				}
				glGenTextures(1, &texture);
				glBindTexture(GL_TEXTURE_2D, texture);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
			}
		}
	}
	if (SUCCEEDED(init)) CoUninitialize();
#endif
}

static std::string pickFile(bool artwork)
{
#ifdef _WIN32
	wchar_t path[32768]{};
	OPENFILENAMEW dialog{};
	dialog.lStructSize = sizeof(dialog);
	dialog.hwndOwner = GetActiveWindow();
	dialog.lpstrFile = path;
	dialog.nMaxFile = 32768;
	dialog.lpstrFilter = artwork ? L"Cover or screenshot\0*.png;*.jpg;*.jpeg;*.bmp\0" : L"All files\0*.*\0";
	dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
	if (GetOpenFileNameW(&dialog)) return paths::toUtf8(path);
#endif
	return {};
}

std::string pickCover() { return pickFile(true); }
std::string pickSettingsFile() { return pickFile(false); }
