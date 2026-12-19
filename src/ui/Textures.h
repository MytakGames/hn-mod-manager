#pragma once

#include <d3d11.h>

#include <filesystem>
#include <map>
#include <string>

#include "imgui.h"
#include "ui/ComPtr.h"

namespace hn::ui {

// PNG / JPEG / GIF files (mod icons, Workshop previews) loaded as Direct3D 11 textures, cached by path.
class Textures {
public:
    explicit Textures(ID3D11Device* device) : device_(device) {}
    // 0 when the file is missing or cannot be decoded (remembered, not retried).
    // `size` receives the image size in pixels (0,0 when it failed).
    // `blank` is set when the whole picture is one flat colour (an empty placeholder).
    ImTextureID get(const std::filesystem::path& file, ImVec2* size = nullptr, bool* blank = nullptr);
    void clear() { cache_.clear(); }

private:
    struct Entry {
        ComPtr<ID3D11ShaderResourceView> srv;
        ImVec2 size{0, 0};
        bool blank = false;
    };
    ID3D11Device* device_;
    std::map<std::wstring, Entry> cache_;
};

}  // namespace hn::ui
