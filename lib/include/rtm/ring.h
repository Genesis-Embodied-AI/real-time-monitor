#ifndef RTM_LIB_RING_H
#define RTM_LIB_RING_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace rtm
{
    // FIFO of bytes with a fixed capacity: it never allocates after construction.
    class Ring
    {
    public:
        Ring() = default;
        Ring(std::size_t capacity);

        std::size_t size() const { return size_; }
        std::size_t free() const { return storage_.size() - size_; }
        bool empty() const { return size_ == 0; }

        // The caller checks free() first.
        void push(void const* data, std::size_t size);

        // The oldest bytes, up to the end of the storage: a writer takes them, then pop()s what it took.
        uint8_t const* front() const;
        std::size_t contiguous() const;
        void pop(std::size_t size);
        void clear();

    private:
        std::vector<uint8_t> storage_{};
        std::size_t head_{0};
        std::size_t size_{0};
    };
}

#endif
