#include "../bridge/roof.hpp"
#include <cassert>

using viz::Point;
int main()
{
    // A bridge spans x=[-2,2]; the camera crosses its edge on a rainy street.
    for (bool upward_facing : {false, true}) {
        auto bridge = [=](Point from, Point to) {
            assert(from.x == to.x && from.z == to.z);
            if (std::abs(from.x) > 2 || from.z < 0 || from.z > 8) return false;
            return upward_facing ? from.y > 18 && to.y < 18 : from.y < 18 && to.y > 18;
        };
        assert(!viz::overhead({-2.1f, 1.7f, 4}, bridge));
        assert(viz::overhead({-1.9f, 1.7f, 4}, bridge));
        assert(!viz::overhead({2.1f, 1.7f, 4}, bridge));
        assert(!viz::overhead({0, 19, 4}, bridge));
    }
    assert(viz::rain_density(0, 23, 1) == 0);
    assert(viz::rain_density(1, 12, .75f) < viz::rain_density(1, 23, .75f));
    assert(viz::rain_density(1, 23, .75f) < viz::rain_density(1, 23, 1));
}
