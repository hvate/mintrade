/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */

#include <ffi.h>
#include <initializer_list>
#include <vector>
#include <memory>

namespace ploutus
{
    namespace utils
    {
        class closure_t
        {
            public:
                closure_t(
                        ffi_type * rett,
                        std::initializer_list<ffi_type*> argts,
                        void (*fun)(ffi_cif *cif, void *ret, void **args, void *user_data),
                        void * user);
                void * get_raw()
                {
                    return raw_;
                }
            private:
                void * raw_;
                std::vector<ffi_type*> argts_;
                std::unique_ptr<ffi_closure, void (*)(ffi_closure*)> closure_;
                ffi_cif cif_;
        };
    }
}

