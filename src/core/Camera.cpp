#include "Camera.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace
{
constexpr float NearPlane = 0.05f;
constexpr float MaxPitch = std::numbers::pi_v<float> / 2.f - 0.01f;
} // namespace

Camera Camera::plan(Vec2f origin, float pixelsPerUnit)
{
    Camera c;
    c.m_kind = Kind::Plan;
    c.m_origin = origin;
    c.m_scale = pixelsPerUnit;
    return c;
}

Camera Camera::free(Vec3f eye, float yaw, float pitch, float fovY, Vec2f viewport)
{
    Camera c;
    c.m_kind = Kind::Perspective;
    c.m_eye = eye;
    c.m_yaw = yaw;
    c.m_pitch = std::clamp(pitch, -MaxPitch, MaxPitch);
    c.m_viewport = viewport;
    c.m_focal = viewport.y * 0.5f / std::tan(fovY * 0.5f);
    return c;
}

Camera Camera::subjective(Vec3f feet, Vec2f facing, float fovY, Vec2f viewport)
{
    const float yaw = util::length(facing) > 1e-4f ? std::atan2(facing.y, facing.x) : 0.f;
    return free(feet + Vec3f{0.f, 0.f, EyeHeight}, yaw, 0.f, fovY, viewport);
}

Vec3f Camera::forward() const
{
    return {std::cos(m_pitch) * std::cos(m_yaw), std::cos(m_pitch) * std::sin(m_yaw), std::sin(m_pitch)};
}

Vec3f Camera::right() const
{
    // Avec y vers le sud, regarder vers l'est (+x) place le sud (+y) à droite.
    return {-std::sin(m_yaw), std::cos(m_yaw), 0.f};
}

Vec3f Camera::up() const
{
    return util::cross(forward(), right());
}

std::optional<ScreenPoint> Camera::project(Vec3f p) const
{
    if (m_kind == Kind::Plan)
        return ScreenPoint{m_origin + Vec2f{p.x, p.y} * m_scale, -p.z};
    const Vec3f rel = p - m_eye;
    const float zc = util::dot(rel, forward());
    if (zc < NearPlane)
        return std::nullopt;
    const float xc = util::dot(rel, right());
    const float yc = util::dot(rel, up());
    return ScreenPoint{{m_viewport.x * 0.5f + xc / zc * m_focal, m_viewport.y * 0.5f - yc / zc * m_focal}, zc};
}

std::optional<Vec3f> Camera::pickPlane(Vec2f s, float z) const
{
    if (m_kind == Kind::Plan)
    {
        const Vec2f g = (s - m_origin) / m_scale;
        return Vec3f{g.x, g.y, z};
    }
    const float sx = (s.x - m_viewport.x * 0.5f) / m_focal;
    const float sy = (m_viewport.y * 0.5f - s.y) / m_focal;
    const Vec3f dir = forward() + right() * sx + up() * sy;
    if (std::abs(dir.z) < 1e-6f)
        return std::nullopt;
    const float t = (z - m_eye.z) / dir.z;
    if (t <= 0.f)
        return std::nullopt;
    return m_eye + dir * t;
}

void Camera::move(float f, float r, float u)
{
    if (m_kind == Kind::Plan)
    {
        // Vue de dessus : on fait glisser la carte (en unités du monde).
        m_origin += Vec2f{-r, f} * m_scale;
        return;
    }
    const Vec3f flat{std::cos(m_yaw), std::sin(m_yaw), 0.f};
    m_eye += flat * f + right() * r + Vec3f{0.f, 0.f, u};
}

void Camera::turn(float dyaw, float dpitch)
{
    m_yaw += dyaw;
    m_pitch = std::clamp(m_pitch + dpitch, -MaxPitch, MaxPitch);
}
