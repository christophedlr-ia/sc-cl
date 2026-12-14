#include "Vehicle.hpp"

const VehicleSpec& vehicleSpec(VehicleType t)
{
    //                                nom          clé          pilote vit.  virage PS    places volant croisière plafond montée combat
    static const VehicleSpec specs[] = {{"Overbike", "overbike", 1, 9.0f, 6.0f, 80.f, 1, false, 0.f, 0.f, 0.f, true},
                                        {"Overboard", "overboard", 3, 8.0f, 7.0f, 50.f, 1, true, 2.5f, 24.f, 5.f, true},
                                        {"Overwing", "overwing", 2, 7.0f, 3.0f, 90.f, 2, true, 3.5f, 30.f, 3.5f, false}};
    return specs[static_cast<int>(t)];
}

const char* vehicleStateName(VehicleState s)
{
    switch (s)
    {
        case VehicleState::Absent: return "non virtualisé";
        case VehicleState::Virtualisation: return "virtualisation";
        case VehicleState::Actif: return "actif";
    }
    return "?";
}
