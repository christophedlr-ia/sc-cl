#pragma once

#include "Util.hpp"

#include <optional>
#include <vector>

// Modèle spatial tridimensionnel d'un territoire (voir docs/ARCHITECTURE-3D.md).
// Indépendant de SFML et de tout moteur de rendu.
//
// Le territoire est une grille de colonnes (une par case). Chaque colonne empile des
// tranches verticales (`Span`) : plateformes praticables (sol, pont, corniche...) ou
// obstacles pleins (tronc d'arbre, pilier...). Le vide entre les tranches, et sous la
// plus basse, est la mer numérique. Plusieurs plateformes peuvent se superposer dans
// une même colonne : c'est ce qui permet les altitudes multiples (passer sous un pont).
//
// La navigation se fait sur un graphe de nœuds (case, niveau) : un nœud est le dessus
// d'une plateforme assez dégagée pour qu'un personnage s'y tienne debout.

struct Span
{
    float bottom = 0.f;   // altitude de la face inférieure
    float top = 0.f;      // altitude de la face supérieure (le sol, pour une plateforme)
    bool walkable = true; // plateforme praticable, ou obstacle plein
};

// Obstacle remarquable (arbre de la forêt...) : en plus de la tranche pleine qui bloque
// sa colonne, il garde un rayon visuel (canopée) pour les rendus.
struct Obstacle
{
    Vec2i cell;
    float bottom = 0.f, top = 0.f;
    float radius = 1.f; // en cases
};

// Un point du graphe de navigation : une case et l'indice de la surface praticable
// dans sa colonne (0 = la plus basse).
struct NavNode
{
    Vec2i cell{-1, -1};
    int level = 0;
    friend bool operator==(NavNode a, NavNode b) = default;
};

class Terrain
{
public:
    // Altitude de la mer numérique.
    static constexpr float SeaLevel = 0.f;
    // Montée maximale entre deux cases voisines (marche / rampe gravie sans sauter).
    static constexpr float MaxStep = 1.25f;
    // Descente maximale (saut vers une plateforme plus basse) ; le graphe est donc orienté.
    static constexpr float MaxDrop = 4.f;
    // Hauteur libre nécessaire au-dessus d'une plateforme pour s'y tenir debout.
    static constexpr float Clearance = 2.f;
    // Vol : marge minimale sous la coque au-dessus de la plus haute tranche d'une colonne.
    static constexpr float FlightGap = 1.f;
    // Niveau des maillons d'un itinéraire aérien (NavNode::level) : « en vol, hors du sol ».
    static constexpr int FlightLevel = -1;

    Terrain() = default;
    Terrain(int w, int h);

    int width() const { return m_w; }
    int height() const { return m_h; }
    bool inside(Vec2i c) const { return c.x >= 0 && c.y >= 0 && c.x < m_w && c.y < m_h; }

    // --- Construction ---
    // Ajoute une tranche à une colonne (les tranches sont gardées triées par altitude).
    void addSpan(Vec2i c, Span s);
    void addObstacle(const Obstacle& o); // ajoute aussi la tranche pleine correspondante
    // Relief brut (champ continu défini partout, y compris au-dessus du vide) : sert à
    // l'ombrage des rendus et à générer l'altitude des plateformes.
    void setRelief(std::vector<float> relief) { m_relief = std::move(relief); }
    // À appeler après la construction : recalcule les nœuds de navigation.
    void finalize();

    // --- Géométrie ---
    const std::vector<Span>& column(Vec2i c) const { return m_columns[index(c)]; }
    const std::vector<Obstacle>& obstacles() const { return m_obstacles; }
    float relief(int x, int y) const;
    // Nombre de surfaces praticables (niveaux) dans la colonne.
    int levels(Vec2i c) const;
    // Altitude du sol du nœud, ou nullopt s'il n'existe pas.
    std::optional<float> surface(NavNode n) const;
    // Niveau praticable le plus proche de l'altitude `z` dans la colonne (-1 si aucun).
    int levelNear(Vec2i c, float z) const;
    // Niveau le plus haut de la colonne (-1 si aucun) : ce que voit une vue de dessus.
    int topLevel(Vec2i c) const { return levels(c) - 1; }
    // Plus haut niveau dont le sol est sous l'altitude `z` (là où l'on atterrit en tombant) ; -1 si aucun.
    int levelBelow(Vec2i c, float z) const;
    // Altitude du sol sous un point, sur le niveau le plus proche de `z` ; nullopt au-dessus du vide.
    std::optional<float> groundBelow(Vec2f p, float z) const;
    // Altitude de référence pour survoler un point : sol le plus haut, ou la mer numérique.
    float overflightBase(Vec2f p) const;
    // Sommet de la plus haute tranche de la colonne (plateforme ou obstacle), ou la mer numérique.
    float columnTop(Vec2i c) const;

    // --- Vol ---
    // Un appareil plafonnant à `ceiling` peut-il survoler la colonne (marge FlightGap comprise) ?
    bool flyable(Vec2i c, float ceiling) const;
    // Itinéraire aérien A* (8 voisins, sans couper les coins) au-dessus des colonnes survolables ;
    // les colonnes trop hautes (obstacles, pics) sont contournées. Vide si impossible ou from == to.
    std::vector<Vec2i> flightPath(Vec2i from, Vec2i to, float ceiling) const;

    // --- Navigation ---
    // Peut-on passer du nœud `a` au nœud voisin `b` (8-voisinage, sans couper les coins) ?
    bool canStep(NavNode a, NavNode b) const;
    // Chemin A* (8 voisins, coût horizontal) ; vide si impossible ou si from == to.
    // Le coût ne compte que la distance horizontale : la verticale contraint (MaxStep,
    // MaxDrop, Clearance) sans pénaliser, comme le faisait la grille 2D.
    std::vector<NavNode> path(NavNode from, NavNode to) const;

private:
    struct Node
    {
        Vec2i cell;
        float top;
    };
    int index(Vec2i c) const { return c.y * m_w + c.x; }
    int nodeId(NavNode n) const;
    // Montée ou descente autorisée entre deux altitudes de sol.
    bool reachable(float from, float to) const { return to - from <= MaxStep && from - to <= MaxDrop; }
    // La case orthogonale `c` offre-t-elle un appui où l'on peut passer depuis `a` ?
    bool hasStepTo(NavNode a, Vec2i c) const;
    // Le corps peut-il passer verticalement de `from` à `to` dans la colonne `c` (en gardant
    // Clearance au-dessus de la tête) sans traverser d'autre tranche que son sol `own` dans
    // cette colonne (sol de départ ou d'arrivée) ?
    bool verticalFree(Vec2i c, float from, float to, float own) const;

    int m_w = 0, m_h = 0;
    std::vector<std::vector<Span>> m_columns;
    std::vector<Obstacle> m_obstacles;
    std::vector<float> m_relief;
    // Nœuds rangés par case (ordre ligne par ligne) puis par niveau croissant.
    std::vector<Node> m_nodes;
    std::vector<int> m_firstNode; // taille w*h + 1 : nœuds de la case i = [first[i], first[i+1])
};
