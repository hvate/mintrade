/*
 * 2026 Hvate
 * All rights reserved.
 *
 * closure_t — 用 libffi 生成 C 函数指针：把带用户数据的回调包装成指定签名的裸函数指针（get_raw），交给只收函数指针的 C 接口。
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
                closure_t(ffi_type* rett, std::initializer_list<ffi_type*> argts, void (*fun)(ffi_cif *cif, void* ret, void** args, void* user_data), void* user);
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

