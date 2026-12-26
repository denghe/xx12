#pragma once

#include <DirectXCollision.h>
#include <DirectXMath.h>
#include <span>

namespace xx {

using Float3 = DirectX::XMFLOAT3;
using Float4 = DirectX::XMFLOAT4;
using Float4x4 = DirectX::XMFLOAT4X4;

// XMFLOAT3/XMFLOAT4 are the storage types. Keep them in objects and containers,
// then load them into XMVECTOR registers for arithmetic.
inline DirectX::XMVECTOR LoadFloat3(Float3 const& value, float w = 0) noexcept {
    return DirectX::XMVectorSet(value.x, value.y, value.z, w);
}

inline DirectX::XMVECTOR LoadFloat4(Float4 const& value) noexcept {
    return DirectX::XMLoadFloat4(&value);
}

inline Float3 StoreFloat3(DirectX::FXMVECTOR value) noexcept {
    Float3 result;
    DirectX::XMStoreFloat3(&result, value);
    return result;
}

inline Float4 StoreFloat4(DirectX::FXMVECTOR value) noexcept {
    Float4 result;
    DirectX::XMStoreFloat4(&result, value);
    return result;
}

inline float LengthSquared3(Float3 const& value) noexcept {
    return DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(LoadFloat3(value)));
}

inline float Length3(Float3 const& value) noexcept {
    return DirectX::XMVectorGetX(DirectX::XMVector3Length(LoadFloat3(value)));
}

inline Float3 Normalize3(Float3 const& value) noexcept {
    return StoreFloat3(DirectX::XMVector3Normalize(LoadFloat3(value)));
}

inline float Dot3(Float3 const& a, Float3 const& b) noexcept {
    return DirectX::XMVectorGetX(DirectX::XMVector3Dot(LoadFloat3(a), LoadFloat3(b)));
}

inline Float3 Cross3(Float3 const& a, Float3 const& b) noexcept {
    return StoreFloat3(DirectX::XMVector3Cross(LoadFloat3(a), LoadFloat3(b)));
}

// DirectXMath uses row vectors. A point is transformed by Scale * Rotation *
// Translation, in that order.
struct Transform3f {
    Float3 position{};
    Float4 rotation{0, 0, 0, 1};
    Float3 scale{1, 1, 1};

    DirectX::XMMATRIX LoadMatrix() const noexcept {
        using namespace DirectX;
        return XMMatrixScalingFromVector(LoadFloat3(scale, 1)) * XMMatrixRotationQuaternion(LoadFloat4(rotation)) *
               XMMatrixTranslationFromVector(LoadFloat3(position, 1));
    }
    Float3 ApplyPoint(Float3 point) const noexcept {
        return StoreFloat3(DirectX::XMVector3TransformCoord(LoadFloat3(point, 1), LoadMatrix()));
    }
    Float3 ApplyVector(Float3 vector) const noexcept {
        return StoreFloat3(DirectX::XMVector3TransformNormal(LoadFloat3(vector), LoadMatrix()));
    }
};

struct Ray3f {
    Float3 origin{};
    Float3 direction{0, 0, 1};
};

struct Aabb3f {
    Float3 minimum{}, maximum{};

    static Aabb3f FromExtrema(DirectX::FXMVECTOR minimum, DirectX::FXMVECTOR maximum) noexcept {
        return {StoreFloat3(minimum), StoreFloat3(maximum)};
    }
    static Aabb3f FromPoints(std::span<Float3 const> points) noexcept {
        if (points.empty()) return {};
        auto lo = LoadFloat3(points.front()), hi = lo;
        for (auto const& point : points.subspan(1)) {
            auto value = LoadFloat3(point);
            lo = DirectX::XMVectorMin(lo, value);
            hi = DirectX::XMVectorMax(hi, value);
        }
        return FromExtrema(lo, hi);
    }
    DirectX::BoundingBox ToBoundingBox() const noexcept {
        DirectX::BoundingBox result;
        DirectX::BoundingBox::CreateFromPoints(result, LoadFloat3(minimum), LoadFloat3(maximum));
        return result;
    }
    bool Intersects(Ray3f ray, float* distance = nullptr) const noexcept {
        auto direction = DirectX::XMVector3Normalize(LoadFloat3(ray.direction));
        float value{};
        bool hit = ToBoundingBox().Intersects(LoadFloat3(ray.origin), direction, value);
        if (hit && distance) *distance = value;
        return hit;
    }
};

} // namespace xx
