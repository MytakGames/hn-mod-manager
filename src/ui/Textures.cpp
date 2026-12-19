#include "ui/Textures.h"

#include <cstdlib>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_GIF
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#endif
#include "stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include "core/Util.h"

namespace hn::ui {

ImTextureID Textures::get(const std::filesystem::path& file, ImVec2* size, bool* blank) {
    if (size) *size = {0, 0};
    if (blank) *blank = false;
    if (file.empty()) return 0;
    const std::wstring key = file.wstring();
    if (auto it = cache_.find(key); it != cache_.end()) {
        if (size) *size = it->second.size;
        if (blank) *blank = it->second.blank;
        return reinterpret_cast<ImTextureID>(it->second.srv.get());
    }
    ImVec2 dims{0, 0};
    bool flat = false;

    ComPtr<ID3D11ShaderResourceView> srv;
    if (const auto bytes = readFile(file)) {
        int w = 0, h = 0, n = 0;
        unsigned char* px = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes->data()),
                                                  static_cast<int>(bytes->size()), &w, &h, &n, 4);
        if (px && (w > 8192 || h > 8192)) {  // not a sensible preview: skip it
            stbi_image_free(px);
            px = nullptr;
        }
        if (px) {
            dims = {static_cast<float>(w), static_cast<float>(h)};
            flat = true;
            const unsigned char* q = px;
            for (size_t i = 4; flat && i < static_cast<size_t>(w) * static_cast<size_t>(h) * 4; i += 4)
                for (int c = 0; c < 4; ++c)
                    if (std::abs(static_cast<int>(px[i + c]) - static_cast<int>(q[c])) > 6) flat = false;
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = static_cast<UINT>(w);
            desc.Height = static_cast<UINT>(h);
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA data{};
            data.pSysMem = px;
            data.SysMemPitch = desc.Width * 4;
            ComPtr<ID3D11Texture2D> tex;
            if (SUCCEEDED(device_->CreateTexture2D(&desc, &data, tex.put()))) {
                D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
                sd.Format = desc.Format;
                sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
                sd.Texture2D.MipLevels = 1;
                device_->CreateShaderResourceView(tex.get(), &sd, srv.put());
            }
            stbi_image_free(px);
        }
    }
    auto& slot = cache_[key];
    slot.srv = std::move(srv);
    slot.size = slot.srv ? dims : ImVec2{0, 0};
    slot.blank = slot.srv && flat;
    if (size) *size = slot.size;
    if (blank) *blank = slot.blank;
    return reinterpret_cast<ImTextureID>(slot.srv.get());
}

}  // namespace hn::ui
