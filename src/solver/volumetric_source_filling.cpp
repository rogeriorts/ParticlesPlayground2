#include <solver/volumetric_source_filling.h>

#include <cmath>
#include <stdexcept>

namespace
{
// Rounding tolerance, in lattice steps: a point that is on the limit up to this is kept
constexpr Real step_tolerance = 1e-7;

// The lattice steps from `seed` that stay between `lower` and `upper` (both already moved
// inward by the margin): first and last, first > last when there are none.
struct StepRange
{
    long long first{0};
    long long last{-1};
};

StepRange steps_between(Real lower, Real upper, Real seed, Real spacing)
{
    StepRange range;
    range.first = static_cast<long long>(std::ceil(((lower - seed) / spacing) - step_tolerance));
    range.last = static_cast<long long>(std::floor(((upper - seed) / spacing) + step_tolerance));
    return range;
}

std::size_t count_of(const StepRange &range)
{
    return range.last < range.first ? 0 : static_cast<std::size_t>(range.last - range.first + 1);
}
} // namespace

std::size_t fill_volumetric_source(const PlaygroundSmartBoxDefinition &box, const Real3 &seed_point,
                                   Real spacing, std::int16_t particle_group_id,
                                   ParticleInitializationHelper &helper)
{
    if (!std::isfinite(spacing) || spacing <= 0)
    {
        throw std::invalid_argument("volumetric source: the spacing must be greater than 0");
    }

    // The seed on the global grid of the spacing, as in the original
    Real3 seed;
    seed.x = std::floor(seed_point.x / spacing) * spacing;
    seed.y = std::floor(seed_point.y / spacing) * spacing;
    seed.z = std::floor(seed_point.z / spacing) * spacing;

    const Real margin = filling_face_margin * spacing;
    const Real3 lower = box.get_box_lower_bounds();
    const Real3 upper = box.get_box_upper_bounds();
    const StepRange x = steps_between(lower.x + margin, upper.x - margin, seed.x, spacing);
    const StepRange y = steps_between(lower.y + margin, upper.y - margin, seed.y, spacing);
    const StepRange z = steps_between(lower.z + margin, upper.z - margin, seed.z, spacing);

    const std::size_t added = count_of(x) * count_of(y) * count_of(z);
    reserve_more(helper, added);
    for (long long k = z.first; k <= z.last; ++k)
    {
        for (long long j = y.first; j <= y.last; ++j)
        {
            for (long long i = x.first; i <= x.last; ++i)
            {
                Real3 position;
                position.x = seed.x + (static_cast<Real>(i) * spacing);
                position.y = seed.y + (static_cast<Real>(j) * spacing);
                position.z = seed.z + (static_cast<Real>(k) * spacing);
                add_particle(helper, position, spacing, particle_group_id,
                             Real3{0, 0, 0}); // at rest: sources have no velocity yet
            }
        }
    }
    return added;
}
