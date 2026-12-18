#include <algorithm>
#include <cstring>

#include "rtm/ring.h"

namespace rtm
{
    Ring::Ring(std::size_t capacity)
        : storage_(capacity)
    {
    }

    void Ring::push(void const* data, std::size_t size)
    {
        auto const* bytes = static_cast<uint8_t const*>(data);
        std::size_t const tail = (head_ + size_) % storage_.size();
        std::size_t const first = std::min(size, storage_.size() - tail);
        std::memcpy(storage_.data() + tail, bytes, first);
        std::memcpy(storage_.data(), bytes + first, size - first);
        size_ += size;
    }

    uint8_t const* Ring::front() const
    {
        return storage_.data() + head_;
    }

    std::size_t Ring::contiguous() const
    {
        return std::min(size_, storage_.size() - head_);
    }

    void Ring::pop(std::size_t size)
    {
        head_ = (head_ + size) % storage_.size();
        size_ -= size;
    }

    void Ring::clear()
    {
        head_ = 0;
        size_ = 0;
    }
}
