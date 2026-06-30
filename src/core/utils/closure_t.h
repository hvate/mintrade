/*
 * 2026 Hvate
 * All rights reserved.
 *
 * closure_t — 本模块核心类型声明。
 */
#include <ffi.h>
#include <vector>
#include <memory>
#include <initializer_list>

namespace ploutus
{
    namespace utils
    {
        class closure_t
        {
            public:
                closure_t(ffi_type* rett, std::initializer_list<ffi_type*> argts, void (*fun)(ffi_cif *cif, void *ret, void **args, void *user_data), void * user);
                void* get_raw()
                {
                    return raw_;
                }

            private:
                void* raw_;
                ffi_cif cif_;
                std::vector<ffi_type*> argts_;
                std::unique_ptr<ffi_closure, void (*)(ffi_closure*)> closure_;
        };
    }
}

