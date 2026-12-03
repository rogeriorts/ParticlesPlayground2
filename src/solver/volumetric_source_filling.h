#pragma once

#include <cstdint>
#include <data/playground_smart_box_definition.h>
#include <solver/particle_initialization_helper.h>

// Fills a volumetric source with particles: a regular lattice with `spacing` between neighbors
// that goes through the seed point, from the seed out to the faces of the box. As in the
// original ParticlesPlayground, the seed is first moved to the global grid of the spacing
// (each coordinate rounded down to a multiple of the spacing), so sources with the same
// spacing line up, and a particle is kept when its center is at least
// filling_face_margin x spacing inside every face of the box.
//
// Unlike the original (a flood fill that checks every new particle against its neighbors), no
// check is made: a box is convex, so the lattice points inside it are found directly, plane by
// plane, which gives the same particles as filling from the seed outwards. Particles of other
// sources are not looked at, so two sources that overlap make overlapping particles.
inline constexpr Real filling_face_margin = 0.1;

// Adds the particles of one source to the helper arrays, all of size = `spacing` and of
// `particle_group_id`. Returns how many were added (0 if the box is too thin for one particle).
// Throws std::invalid_argument if the spacing is not a finite number greater than 0.
std::size_t fill_volumetric_source(const PlaygroundSmartBoxDefinition &box, const Real3 &seed_point,
                                   Real spacing, std::int16_t particle_group_id,
                                   ParticleInitializationHelper &helper);
