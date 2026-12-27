#pragma once
#include "painter.h"
#include <memory>

/** A video, GIF or picture chosen by the user. */
class Media {
public:
    virtual ~Media() = default;
    virtual bool Update(double seconds) = 0;  // true when there is something to show

    virtual void Pause(bool) {}

    virtual bool Failed() const { return false; }

    ComPtr<ID3D11ShaderResourceView> view;
    int w = 0, h = 0;
};

// Null if it can't be opened, with the reason in "why"
std::unique_ptr<Media> OpenMedia(const std::wstring& file, ID3D11Device* dev, ID3D11DeviceContext* ctx,
                                 std::string& why);
