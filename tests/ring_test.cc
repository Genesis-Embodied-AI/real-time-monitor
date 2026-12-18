#include <cstdint>
#include <vector>

#include "test_helpers.h"
#include "rtm/ring.h"

bool test_ring_wraps_around()
{
    Ring ring(10);
    CHECK(ring.empty() and ring.free() == 10, "a new ring should be empty");

    uint8_t const first[] = {1, 2, 3, 4, 5, 6, 7};
    ring.push(first, sizeof(first));
    ring.pop(5);
    CHECK(ring.size() == 2 and ring.free() == 8, "pop() should release the oldest bytes");

    // Wraps past the end of the storage.
    uint8_t const second[] = {8, 9, 10, 11, 12, 13};
    ring.push(second, sizeof(second));
    CHECK(ring.size() == 8, "push() should append after the oldest bytes");

    std::vector<uint8_t> read;
    while (not ring.empty())
    {
        std::size_t const contiguous = ring.contiguous();
        read.insert(read.end(), ring.front(), ring.front() + contiguous);
        ring.pop(contiguous);
    }
    CHECK((read == std::vector<uint8_t>{6, 7, 8, 9, 10, 11, 12, 13}), "bytes should come out in order");
    return true;
}
