// SPDX-License-Identifier: GPL-2.0-or-later
#include "artwork.h"
#include <SDL_opengl.h>
#include <algorithm>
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
