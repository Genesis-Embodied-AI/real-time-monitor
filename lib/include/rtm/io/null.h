#ifndef RTM_LIB_IO_NULL_H
#define RTM_LIB_IO_NULL_H

#include "rtm/io/io.h"

namespace rtm
{
    // Do nothing - stub
    class NullIO final : public AbstractIO
    {
    public:
        NullIO()
        {
            supported_modes_ = access::Mode::READ_ONLY | access::Mode::WRITE_ONLY | access::Mode::READ_WRITE;
        }
        virtual ~NullIO() = default;

        int64_t read(void*, int64_t) override { return 0; }
        int64_t write(void const*, int64_t data_size) override { return data_size; }

        std::error_code seek(int64_t) override { return {}; }

    protected:
        std::error_code do_open(access::Mode) override { return {}; }
        std::error_code do_close() override { return {}; }
    };
}

#endif
