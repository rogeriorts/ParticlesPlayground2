#pragma once

#include <cstdint>

// Two particles closer than the reach of the SPH kernel, as the NeighborsPair of the original
// ParticlesPlayground: an entry of PARTICLE_NEIGHBORS. Each pair is stored once, by its *home*
// particle (see search_particle_neighbors): `near_id` is then a neighbor of `home_id` and
// `home_id` a neighbor of `near_id`.
struct NeighborsPair
{
    std::int32_t home_id{0};
    std::int32_t near_id{0};
};
