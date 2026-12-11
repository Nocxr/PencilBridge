#include "clipboard_codec.h"
#include <wincodec.h>
#include <objbase.h>
#include <cstring>
#include <algorithm>

namespace {
// Each operation owns its own COM apartment reference and WIC factory.
struct WicScope
{
    HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IWICImagingFactory* factory = nullptr;
    WicScope()
    {
        if (SUCCEEDED(com) || com == RPC_E_CHANGED_MODE)
        {
            CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
        }
    }
    ~WicScope()
    {
        if (factory) factory->Release();
        if (SUCCEEDED(com)) CoUninitialize();
    }
    WicScope(const WicScope&) = delete;
    WicScope& operator=(const WicScope&) = delete;
};

}

bool EncodeBitmapToPng(HBITMAP bitmap, std::vector<uint8_t>& png)
{
    png.clear();
    WicScope wic;
    if (!bitmap || !wic.factory)
    {
        return false;
    }

    IWICBitmap* source = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    IPropertyBag2* properties = nullptr;
    IStream* stream = nullptr;

    HRESULT hr = wic.factory->CreateBitmapFromHBITMAP(
        bitmap,
        nullptr,
        WICBitmapIgnoreAlpha,
        &source);

    if (SUCCEEDED(hr))
    {
        hr = CreateStreamOnHGlobal(nullptr, TRUE, &stream);
    }
    if (SUCCEEDED(hr))
    {
        hr = wic.factory->CreateEncoder(
            GUID_ContainerFormatPng,
            nullptr,
            &encoder);
    }
    if (SUCCEEDED(hr))
    {
        hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
    }
    if (SUCCEEDED(hr))
    {
        hr = encoder->CreateNewFrame(&frame, &properties);
    }
    if (SUCCEEDED(hr))
    {
        hr = frame->Initialize(properties);
    }

    UINT width = 0;
    UINT height = 0;
    if (SUCCEEDED(hr))
    {
        hr = source->GetSize(&width, &height);
    }
    if (SUCCEEDED(hr))
    {
        hr = frame->SetSize(width, height);
    }
    if (SUCCEEDED(hr))
    {
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
        hr = frame->SetPixelFormat(&format);
    }
    if (SUCCEEDED(hr))
    {
        hr = frame->WriteSource(source, nullptr);
    }
    if (SUCCEEDED(hr))
    {
        hr = frame->Commit();
    }
    if (SUCCEEDED(hr))
    {
        hr = encoder->Commit();
    }

    if (SUCCEEDED(hr))
    {
        STATSTG stat{};
        hr = stream->Stat(&stat, STATFLAG_NONAME);
        if (SUCCEEDED(hr) && stat.cbSize.QuadPart > 0 &&
            stat.cbSize.QuadPart <= static_cast<ULONGLONG>(32 * 1024 * 1024))
        {
            png.resize(static_cast<size_t>(stat.cbSize.QuadPart));
            LARGE_INTEGER zero{};
            stream->Seek(zero, STREAM_SEEK_SET, nullptr);
            ULONG read = 0;
            hr = stream->Read(
                png.data(),
                static_cast<ULONG>(png.size()),
                &read);
            if (FAILED(hr) || read != png.size())
            {
                png.clear();
                hr = E_FAIL;
            }
        }
        else
        {
            hr = E_FAIL;
        }
    }

    if (properties) properties->Release();
    if (frame) frame->Release();
    if (encoder) encoder->Release();
    if (stream) stream->Release();
    if (source) source->Release();

    return SUCCEEDED(hr) && !png.empty();
}

bool DecodePngToDibV5(const uint8_t* png, size_t pngSize, HGLOBAL& dibOut)
{
    dibOut = nullptr;
    WicScope wic;
    constexpr uint8_t signature[]{137, 80, 78, 71, 13, 10, 26, 10};
    if (!png || pngSize < sizeof(signature) || pngSize > 32u * 1024u * 1024u ||
        std::memcmp(png, signature, sizeof(signature)) != 0 || !wic.factory)
    {
        return false;
    }

    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;

    HRESULT hr = wic.factory->CreateStream(&stream);
    if (SUCCEEDED(hr))
    {
        hr = stream->InitializeFromMemory(
            const_cast<BYTE*>(reinterpret_cast<const BYTE*>(png)),
            static_cast<DWORD>(pngSize));
    }
    if (SUCCEEDED(hr))
    {
        hr = wic.factory->CreateDecoderFromStream(
            stream,
            nullptr,
            WICDecodeMetadataCacheOnLoad,
            &decoder);
    }
    if (SUCCEEDED(hr))
    {
        hr = decoder->GetFrame(0, &frame);
    }
    if (SUCCEEDED(hr))
    {
        hr = wic.factory->CreateFormatConverter(&converter);
    }
    if (SUCCEEDED(hr))
    {
        hr = converter->Initialize(
            frame,
            GUID_WICPixelFormat32bppBGRA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeCustom);
    }

    UINT width = 0;
    UINT height = 0;
    if (SUCCEEDED(hr))
    {
        hr = converter->GetSize(&width, &height);
    }

    if (SUCCEEDED(hr) && (width == 0 || height == 0 || width > 16384 || height > 16384 ||
        static_cast<uint64_t>(width) * height > 64ull * 1024 * 1024)) hr = E_INVALIDARG;
    const size_t stride = SUCCEEDED(hr) ? static_cast<size_t>(width) * 4 : 0;
    const size_t pixelBytes = stride * static_cast<size_t>(height);
    const size_t totalBytes = sizeof(BITMAPV5HEADER) + pixelBytes;

    if (SUCCEEDED(hr) &&
        width > 0 &&
        height > 0 &&
        stride <= MAXDWORD &&
        pixelBytes <= MAXDWORD &&
        totalBytes <= static_cast<size_t>(MAXDWORD))
    {
        dibOut = GlobalAlloc(GMEM_MOVEABLE, totalBytes);
        if (!dibOut)
        {
            hr = E_OUTOFMEMORY;
        }
    }

    if (SUCCEEDED(hr))
    {
        auto* memory = static_cast<uint8_t*>(GlobalLock(dibOut));
        if (!memory)
        {
            hr = E_FAIL;
        }
        else
        {
            auto* header = reinterpret_cast<BITMAPV5HEADER*>(memory);
            ZeroMemory(header, sizeof(*header));
            header->bV5Size = sizeof(BITMAPV5HEADER);
            header->bV5Width = static_cast<LONG>(width);
            header->bV5Height = -static_cast<LONG>(height);
            header->bV5Planes = 1;
            header->bV5BitCount = 32;
            header->bV5Compression = BI_BITFIELDS;
            header->bV5SizeImage = static_cast<DWORD>(pixelBytes);
            header->bV5RedMask = 0x00FF0000;
            header->bV5GreenMask = 0x0000FF00;
            header->bV5BlueMask = 0x000000FF;
            header->bV5AlphaMask = 0xFF000000;
            header->bV5CSType = LCS_sRGB;

            BYTE* pixels = memory + sizeof(BITMAPV5HEADER);
            hr = converter->CopyPixels(
                nullptr,
                static_cast<UINT>(stride),
                static_cast<UINT>(pixelBytes),
                pixels);
            GlobalUnlock(dibOut);
        }
    }

    if (converter) converter->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (stream) stream->Release();

    if (FAILED(hr) && dibOut)
    {
        GlobalFree(dibOut);
        dibOut = nullptr;
    }

    return SUCCEEDED(hr) && dibOut != nullptr;
}

