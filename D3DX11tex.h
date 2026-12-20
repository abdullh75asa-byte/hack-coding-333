// language: C++, file: shim/D3DX11tex.h — WIC-backed replacement for the legacy DX SDK header
#pragma once
#ifndef D3DX11TEX_SHIM_H
#define D3DX11TEX_SHIM_H

#include <d3d11.h>
#include <objbase.h>
#include <wincodec.h>
#include <vector>

struct D3DX11_IMAGE_INFO
{
    UINT Width, Height, Depth, ArraySize, MipLevels;
    DXGI_FORMAT Format;
    D3D11_RESOURCE_DIMENSION ResourceDimension;
    UINT MiscFlags;
};

struct D3DX11_IMAGE_LOAD_INFO
{
    UINT Width, Height, Depth, FirstMipLevel, MipLevels;
    D3D11_USAGE Usage;
    UINT BindFlags, CpuAccessFlags, MiscFlags;
    DXGI_FORMAT Format, Filter;
    UINT FilterFlags;
};

struct ID3DX11ThreadPump; // unused, kept for signature parity

namespace d3dx11shim
{
    inline bool decode(IWICImagingFactory* wic, const wchar_t* path,
        std::vector<BYTE>& rgba, UINT& w, UINT& h)
    {
        if (!wic || !path) return false;

        IWICBitmapDecoder* dec = nullptr;
        if (FAILED(wic->CreateDecoderFromFilename(path, nullptr, GENERIC_READ,
            WICDecodeMetadataCacheOnLoad, &dec)))
            return false;

        IWICBitmapFrameDecode* frame = nullptr;
        IWICFormatConverter* conv = nullptr;
        bool ok = false;

        do
        {
            if (FAILED(dec->GetFrame(0, &frame))) break;
            if (FAILED(wic->CreateFormatConverter(&conv))) break;
            if (FAILED(conv->Initialize(frame, GUID_WICPixelFormat32bppRGBA,
                WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
                break;
            if (FAILED(conv->GetSize(&w, &h)) || !w || !h) break;

            rgba.resize((size_t)w * h * 4);
            ok = SUCCEEDED(conv->CopyPixels(nullptr, w * 4, (UINT)rgba.size(), rgba.data()));
        } while (false);

        if (conv)  conv->Release();
        if (frame) frame->Release();
        dec->Release();
        return ok;
    }

    inline HRESULT make_texture(ID3D11Device* dev, const wchar_t* path, ID3D11Texture2D** out)
    {
        if (!dev || !out) return E_POINTER;
        *out = nullptr;

        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); // RPC_E_CHANGED_MODE is fine

        IWICImagingFactory* wic = nullptr;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
            __uuidof(IWICImagingFactory), (void**)&wic)))
            return E_FAIL;

        std::vector<BYTE> rgba; UINT w = 0, h = 0;
        const bool decoded = decode(wic, path, rgba, w, h);
        wic->Release();
        if (!decoded) return E_FAIL;

        D3D11_TEXTURE2D_DESC td{};
        td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA sd{};
        sd.pSysMem = rgba.data();
        sd.SysMemPitch = w * 4;

        return dev->CreateTexture2D(&td, &sd, out);
    }

    inline std::wstring widen(LPCSTR s)
    {
        if (!s) return L"";
        const int n = MultiByteToWideChar(CP_ACP, 0, s, -1, nullptr, 0);
        std::wstring w(n ? n - 1 : 0, L'\0');
        if (n > 1) MultiByteToWideChar(CP_ACP, 0, s, -1, &w[0], n);
        return w;
    }
}

inline HRESULT D3DX11CreateTextureFromFileW(ID3D11Device* dev, LPCWSTR file,
    const D3DX11_IMAGE_LOAD_INFO*, ID3DX11ThreadPump*, ID3D11Resource** res, HRESULT* hr)
{
    ID3D11Texture2D* tex = nullptr;
    const HRESULT r = d3dx11shim::make_texture(dev, file, &tex);
    if (hr) *hr = r;
    if (SUCCEEDED(r) && res) { *res = tex; return r; }
    if (tex) tex->Release();
    return r;
}

inline HRESULT D3DX11CreateTextureFromFileA(ID3D11Device* dev, LPCSTR file,
    const D3DX11_IMAGE_LOAD_INFO* li, ID3DX11ThreadPump* tp, ID3D11Resource** res, HRESULT* hr)
{
    return D3DX11CreateTextureFromFileW(dev, d3dx11shim::widen(file).c_str(), li, tp, res, hr);
}

inline HRESULT D3DX11CreateShaderResourceViewFromFileW(ID3D11Device* dev, LPCWSTR file,
    const D3DX11_IMAGE_LOAD_INFO*, ID3DX11ThreadPump*, ID3D11ShaderResourceView** srv, HRESULT* hr)
{
    if (!dev || !srv) return E_POINTER;
    *srv = nullptr;

    ID3D11Texture2D* tex = nullptr;
    HRESULT r = d3dx11shim::make_texture(dev, file, &tex);
    if (SUCCEEDED(r))
    {
        D3D11_SHADER_RESOURCE_VIEW_DESC sv{};
        sv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        sv.Texture2D.MipLevels = 1;
        r = dev->CreateShaderResourceView(tex, &sv, srv);
        tex->Release();
    }
    if (hr) *hr = r;
    return r;
}

inline HRESULT D3DX11CreateShaderResourceViewFromFileA(ID3D11Device* dev, LPCSTR file,
    const D3DX11_IMAGE_LOAD_INFO* li, ID3DX11ThreadPump* tp, ID3D11ShaderResourceView** srv, HRESULT* hr)
{
    return D3DX11CreateShaderResourceViewFromFileW(dev, d3dx11shim::widen(file).c_str(), li, tp, srv, hr);
}

#define D3DX11CreateTextureFromFile             D3DX11CreateTextureFromFileA
#define D3DX11CreateShaderResourceViewFromFile  D3DX11CreateShaderResourceViewFromFileA

#endif