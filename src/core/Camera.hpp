#pragma once

#include "Util.hpp"

#include <optional>

// Caméra sur l'espace 3D de Lyoko (voir docs/ARCHITECTURE-3D.md). Uniquement des
// mathématiques de projection, sans SFML ni moteur de rendu :
//  - Plan        : vue de dessus orthogonale, celle de la carte 2D actuelle du pupitre ;
//  - Perspective : caméra libre (position + lacet/tangage) ou vue subjective d'un
//                  Lyokoguerrier. Prévue pour un futur rendu 3D.
//
// Coordonnées écran : en pixels, origine en haut à gauche, y vers le bas.

struct ScreenPoint
{
    Vec2f pos;
    float depth = 0.f; // distance le long de l'axe de visée (Plan : -altitude) ; tri du plus loin au plus proche
};

class Camera
{
public:
    enum class Kind
    {
        Plan,
        Perspective
    };

    // Hauteur des yeux d'un Lyokoguerrier au-dessus de son sol, pour la vue subjective.
    static constexpr float EyeHeight = 1.6f;

    // Vue de dessus : la case (x, y) s'affiche à origin + (x, y) * pixelsPerUnit ; l'altitude est ignorée.
    static Camera plan(Vec2f origin, float pixelsPerUnit);
    // Caméra libre. yaw : angle horizontal depuis +x vers +y (radians) ; pitch : vers le haut.
    static Camera free(Vec3f eye, float yaw, float pitch, float fovY, Vec2f viewport);
    // Vue subjective depuis les pieds d'un personnage orienté selon `facing` (horizontal).
    static Camera subjective(Vec3f feet, Vec2f facing, float fovY, Vec2f viewport);

    Kind kind() const { return m_kind; }
    Vec3f eye() const { return m_eye; }
    float yaw() const { return m_yaw; }
    float pitch() const { return m_pitch; }
    Vec3f forward() const;
    Vec3f right() const;
    Vec3f up() const;

    // Projection d'un point du monde ; nullopt s'il est derrière la caméra (perspective).
    std::optional<ScreenPoint> project(Vec3f world) const;
    // Point du plan horizontal d'altitude z sous un pixel (pour la sélection à la souris) ;
    // nullopt si le rayon ne coupe pas ce plan devant la caméra.
    std::optional<Vec3f> pickPlane(Vec2f screen, float z = 0.f) const;

    // Déplacements de la caméra libre (repère de la caméra, horizontalement pour avancer).
    void move(float forwardAmount, float rightAmount, float upAmount);
    void turn(float dyaw, float dpitch);

private:
    Kind m_kind = Kind::Plan;
    // Plan
    Vec2f m_origin{};
    float m_scale = 1.f;
    // Perspective
    Vec3f m_eye{};
    float m_yaw = 0.f, m_pitch = 0.f;
    float m_focal = 1.f; // distance focale en pixels
    Vec2f m_viewport{};
};
